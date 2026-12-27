"""Exercise audio conversion, single-use delivery and HA media handling."""

import asyncio
import io
import subprocess
import tempfile
import unittest
import wave
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import AsyncMock, Mock, patch

import imageio_ffmpeg
from aiohttp import ClientSession, ClientTimeout
from homeassistant.exceptions import HomeAssistantError

from custom_components.smart_matrix_display.announcement import (
    MAX_SOURCE,
    play_clip,
    read_clip,
    wav_clip,
)
from custom_components.smart_matrix_display.media_player import SmartMatrixMediaPlayer


def silence(seconds=0.1):
    """Use silent audio so the tests do not require a recorded fixture."""
    buffer = io.BytesIO()
    with wave.open(buffer, "wb") as writer:
        writer.setparams((2, 2, 22050, 0, "NONE", ""))
        writer.writeframes(b"\0" * (int(seconds * 22050) * 4))
    return buffer.getvalue()


class ConversionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.binary = imageio_ffmpeg.get_ffmpeg_exe()

    def test_wav_is_normalized_and_mp3_is_decoded(self):
        source = silence()
        mp3 = subprocess.run(
            [
                self.binary,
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
            input=source,
            capture_output=True,
            check=True,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        ).stdout
        for extension, data in (("wav", source), ("mp3", mp3)):
            with self.subTest(extension=extension):
                result = wav_clip(self.binary, data, extension)
                with wave.open(io.BytesIO(result)) as reader:
                    self.assertEqual(
                        (
                            reader.getnchannels(),
                            reader.getsampwidth(),
                            reader.getframerate(),
                        ),
                        (1, 2, 16000),
                    )
                    self.assertGreater(reader.getnframes(), 0)
                    self.assertLessEqual(reader.getnframes(), 8 * 16000)

    def test_invalid_large_and_long_sources_are_rejected(self):
        for extension, data in (
            ("m3u", b"http://example.test/"),
            ("mp3", b"invalid"),
            ("wav", b""),
            ("wav", b"x" * (MAX_SOURCE + 1)),
            ("wav", silence(9)),
        ):
            with (
                self.subTest(extension=extension, size=len(data)),
                self.assertRaises(HomeAssistantError),
            ):
                wav_clip(self.binary, data, extension)

    def test_media_file_stays_in_configured_directory(self):
        with tempfile.TemporaryDirectory() as folder:
            base = Path(folder)
            media = base / "media"
            media.mkdir()
            source = media / "silent.wav"
            source.write_bytes(silence())
            self.assertEqual(read_clip(source, [str(media)]), silence())
            outside = base / "private.wav"
            outside.write_bytes(silence())
            with self.assertRaises(HomeAssistantError):
                read_clip(outside, [str(media)])
            with self.assertRaises(HomeAssistantError):
                read_clip(media, [str(media)])


class DeliveryTests(unittest.IsolatedAsyncioTestCase):
    loop_factory = asyncio.SelectorEventLoop

    async def test_offer_is_single_use_and_closes_after_playback(self):
        data = silence()
        api = SimpleNamespace(base_url="http://127.0.0.1:80")
        address = None

        async def receive(url, content_type):
            nonlocal address
            address = url
            self.assertEqual(content_type, "audio/wav")
            async with ClientSession() as session:
                async with session.get(url) as response:
                    self.assertEqual(response.status, 200)
                    self.assertEqual(response.headers["Cache-Control"], "no-store")
                    self.assertEqual(await response.read(), data)
                async with session.get(url) as response:
                    self.assertEqual(response.status, 404)

        api.async_play_audio_url = receive
        await play_clip(api, data)
        async with ClientSession(timeout=ClientTimeout(total=1)) as session:
            with self.assertRaises(OSError):
                await session.get(address)

    async def test_not_fetched_or_remote_device_does_not_succeed(self):
        api = SimpleNamespace(
            base_url="http://127.0.0.1", async_play_audio_url=AsyncMock()
        )
        with self.assertRaises(HomeAssistantError):
            await play_clip(api, silence())
        api.base_url = "http://8.8.8.8"
        api.async_play_audio_url.reset_mock()
        with self.assertRaises(HomeAssistantError):
            await play_clip(api, silence())
        api.async_play_audio_url.assert_not_called()

    async def test_listener_closes_when_cancelled(self):
        offered = asyncio.Future()
        api = SimpleNamespace(base_url="http://127.0.0.1")

        async def receive(url, content_type):
            offered.set_result(url)
            await asyncio.Event().wait()

        api.async_play_audio_url = receive
        task = asyncio.create_task(play_clip(api, silence()))
        address = await asyncio.wait_for(offered, 2)
        task.cancel()
        with self.assertRaises(asyncio.CancelledError):
            await task
        async with ClientSession(timeout=ClientTimeout(total=1)) as session:
            with self.assertRaises(OSError):
                await session.get(address)


class MediaPlayerTests(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.api = AsyncMock()
        self.coordinator = SimpleNamespace(data={}, async_request_refresh=AsyncMock())
        self.entity = SmartMatrixMediaPlayer(
            self.coordinator, self.api, "test", "Matrix"
        )
        self.entity.hass = SimpleNamespace(
            config=SimpleNamespace(
                components=set(),
                internal_url="https://ha.example.test",
                external_url=None,
                media_dirs={},
            ),
            async_add_executor_job=AsyncMock(),
        )
        self.entity._play_clip = AsyncMock()

    async def test_tts_and_legacy_wav(self):
        with patch(
            "homeassistant.components.tts.async_get_media_source_audio",
            new_callable=AsyncMock,
            return_value=("mp3", b"tts"),
        ) as tts:
            await self.entity.async_play_media(
                "music", "media-source://tts/tts.provider?message=Hallo"
            )
            tts.assert_awaited_once_with(self.entity.hass, "tts.provider?message=Hallo")
            self.entity._play_clip.assert_awaited_once_with("mp3", b"tts")
        await self.entity.async_play_media(
            "music", "http://matrix.test/announcement.wav"
        )
        self.api.async_play_audio_url.assert_awaited_once_with(
            "http://matrix.test/announcement.wav", "audio/wav"
        )

    async def test_local_media_source_reads_from_ha_media_root(self):
        item = SimpleNamespace(
            path="media/bell.mp3", mime_type="audio/mpeg", url="/media/bell.mp3"
        )
        self.entity.hass.config.media_dirs = {"local": "media"}
        self.entity.hass.async_add_executor_job.return_value = b"mp3"
        with patch(
            "homeassistant.components.media_source.async_resolve_media",
            new_callable=AsyncMock,
            return_value=item,
        ):
            await self.entity.async_play_media(
                "music", "media-source://media_source/local/bell.mp3"
            )
        self.entity.hass.async_add_executor_job.assert_awaited_once_with(
            read_clip, Path(item.path), ["media"]
        )
        self.entity._play_clip.assert_awaited_once_with("mp3", b"mp3")

    async def test_remote_mp3_and_embedded_credentials_are_rejected(self):
        for address in (
            "https://other.example.test/clip.mp3",
            "https://user:secret@ha.example.test/clip.mp3",
        ):
            with self.assertRaises(HomeAssistantError):
                await self.entity.async_play_media("music", address)
        self.entity._play_clip.assert_not_called()
        self.api.async_play_audio_url.assert_not_called()

    async def test_https_is_downloaded_from_the_configured_ha_origin(self):
        async def chunks(size):
            yield b"RIFFwav"

        response = SimpleNamespace(
            status=200, content=SimpleNamespace(iter_chunked=chunks)
        )
        context = AsyncMock()
        context.__aenter__.return_value = response
        session = SimpleNamespace(get=Mock(return_value=context))
        with patch(
            "custom_components.smart_matrix_display.media_player.async_get_clientsession",
            return_value=session,
        ):
            await self.entity.async_play_media(
                "audio/wav", "https://ha.example.test/api/tts/test.wav"
            )
        self.assertFalse(session.get.call_args.kwargs["allow_redirects"])
        self.entity._play_clip.assert_awaited_once_with("wav", b"RIFFwav")

    async def test_large_ha_download_and_redirect_are_rejected(self):
        async def chunks(size):
            yield b"x" * (MAX_SOURCE + 1)

        response = SimpleNamespace(
            status=200, content=SimpleNamespace(iter_chunked=chunks)
        )
        context = AsyncMock()
        context.__aenter__.return_value = response
        session = SimpleNamespace(get=Mock(return_value=context))
        with patch(
            "custom_components.smart_matrix_display.media_player.async_get_clientsession",
            return_value=session,
        ):
            with self.assertRaises(HomeAssistantError):
                await self.entity.async_play_media(
                    "audio/mpeg", "https://ha.example.test/clip.mp3"
                )
            response.status = 302
            with self.assertRaises(HomeAssistantError):
                await self.entity.async_play_media(
                    "audio/mpeg", "https://ha.example.test/clip.mp3"
                )
        self.entity._play_clip.assert_not_called()
