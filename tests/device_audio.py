"""Validate media delivery against a specified display, using silent fixtures."""

import argparse
import asyncio
import io
import os
import shutil
import subprocess
import sys
import tempfile
import wave
from pathlib import Path
from types import MappingProxyType
from unittest.mock import AsyncMock, patch

import imageio_ffmpeg
from aiohttp import ClientSession
from homeassistant import auth, bootstrap, config_entries, core, loader
from homeassistant.helpers import entity_registry as er
from homeassistant.setup import async_setup_component


async def run(folder, host, device_id):
    shutil.copytree(
        "custom_components/smart_matrix_display",
        folder / "custom_components/smart_matrix_display",
    )
    sys.path.insert(0, str(folder))
    hass = core.HomeAssistant(str(folder))
    loader.async_setup(hass)
    hass.config.skip_pip = True
    hass.config_entries = config_entries.ConfigEntries(hass, {})
    try:
        assert await bootstrap.async_load_base_functionality(hass)
        hass.auth = await auth.auth_manager_from_config(hass, [], [])
        assert await async_setup_component(hass, "network", {})
        binary = imageio_ffmpeg.get_ffmpeg_exe()
        if os.name == "nt":
            # Windows' selector loop supports HA's DNS resolver, while this
            # test uses a worker thread for subprocesses, as the integration does.
            from homeassistant.components.ffmpeg import DATA_FFMPEG, FFmpegManager

            hass.data[DATA_FFMPEG] = FFmpegManager(hass, binary)
            hass.config.components.add("ffmpeg")
        else:
            assert await async_setup_component(
                hass, "ffmpeg", {"ffmpeg": {"ffmpeg_bin": binary}}
            )
        from custom_components.smart_matrix_display.api import SmartMatrixApiClient

        async with ClientSession() as session:
            client = SmartMatrixApiClient(session, host, 80)
            before = await client.async_get_status()
            original_config = await client.async_get_config()
            audio_before = await client.async_get_audio_status()
            assert before["online"] and before["device_id"] == device_id
            assert before["mode"] == "CLOCK" and not before["active_event_ids"]
            assert audio_before["speakerConnected"] and audio_before["state"] == "IDLE"
            entry = config_entries.ConfigEntry(
                data={"host": host, "port": 80},
                discovery_keys=MappingProxyType({}),
                domain="smart_matrix_display",
                version=1,
                minor_version=1,
                options={},
                source="user",
                subentries_data=[],
                title="Audio Test Matrix",
                unique_id=device_id,
            )
            await hass.config_entries.async_add(entry)
            await hass.async_block_till_done()
            assert entry.state == config_entries.ConfigEntryState.LOADED
            entities = er.async_entries_for_config_entry(
                er.async_get(hass), entry.entry_id
            )
            target = next(
                item.entity_id
                for item in entities
                if item.unique_id == device_id + "_speaker"
            )
            buffer = io.BytesIO()
            with wave.open(buffer, "wb") as writer:
                writer.setparams((1, 2, 16000, 0, "NONE", ""))
                writer.writeframes(b"\0" * 3200)
            mp3 = await asyncio.to_thread(
                lambda: (
                    subprocess.run(
                        [
                            binary,
                            "-v",
                            "error",
                            "-f",
                            "wav",
                            "-i",
                            "pipe:0",
                            "-f",
                            "mp3",
                            "pipe:1",
                        ],
                        input=buffer.getvalue(),
                        capture_output=True,
                        check=True,
                        creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
                    ).stdout
                )
            )
            # Only the speech provider is simulated. The HA service, conversion,
            # HTTP delivery, firmware decoder and audio hardware run normally.
            with patch(
                "homeassistant.components.tts.async_get_media_source_audio",
                new_callable=AsyncMock,
                return_value=("mp3", mp3),
            ):
                await hass.services.async_call(
                    "media_player",
                    "play_media",
                    {
                        "media_content_type": "music",
                        "media_content_id": "media-source://tts/test?message=SilentTest",
                    },
                    target={"entity_id": target},
                    blocking=True,
                )
            await asyncio.sleep(1)
            after = await client.async_get_status()
            audio_after = await client.async_get_audio_status()
            assert (
                after["device_id"] == device_id and after["uptime"] >= before["uptime"]
            )
            assert (
                after["mode"] == "CLOCK"
                and after["active_layout"] == before["active_layout"]
            )
            assert not after["active_event_ids"] and after["time_synced"]
            assert (
                audio_after["state"] == "IDLE"
                and audio_after["volume"] == audio_before["volume"]
            )
            assert await client.async_get_config() == original_config
            print(
                "HA media_player.play_media, MP3 conversion, LAN delivery and decoder passed"
            )
            print(
                "Firmware",
                after["firmware"],
                "volume",
                audio_after["volume"],
                "mode",
                after["mode"],
            )
            await hass.config_entries.async_unload(entry.entry_id)
    finally:
        await hass.async_stop(force=True)


if __name__ == "__main__":
    arguments = argparse.ArgumentParser()
    arguments.add_argument("--host", required=True)
    arguments.add_argument("--device-id", required=True)
    options = arguments.parse_args()
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as temporary:
        asyncio.run(
            run(Path(temporary), options.host, options.device_id),
            loop_factory=asyncio.SelectorEventLoop,
        )
