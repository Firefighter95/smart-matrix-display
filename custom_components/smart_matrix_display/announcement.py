"""Convert short HA announcements and hand them to one specific LAN display."""

from __future__ import annotations

import asyncio
import io
import ipaddress
import secrets
import socket
import subprocess
import wave
from pathlib import Path

from aiohttp import web
from homeassistant.exceptions import HomeAssistantError
from yarl import URL

MAX_SOURCE = 4 * 1024 * 1024
MAX_SAMPLES = 8 * 16000


def read_clip(path: Path, directories: list[str]) -> bytes:
    """Accept only a file resolved by HA within one of its media roots."""
    resolved = path.resolve(strict=True)
    if not any(resolved.is_relative_to(Path(root).resolve()) for root in directories):
        raise HomeAssistantError("Audiobestand staat buiten de mediamappen")
    if not resolved.is_file() or resolved.stat().st_size > MAX_SOURCE:
        raise HomeAssistantError("Kies een audiobestand van maximaal 4 MB")
    with resolved.open("rb") as source:
        return source.read(MAX_SOURCE + 1)


def wav_clip(binary: str, data: bytes, extension: str) -> bytes:
    """Only decode in-memory MP3/WAV, without URL or playlist support."""
    fmt = extension.lower().lstrip(".")
    if fmt not in ("mp3", "wav") or not 0 < len(data) <= MAX_SOURCE:
        raise HomeAssistantError("Gebruik een MP3- of WAV-fragment tot 4 MB")
    try:
        pcm = subprocess.run(
            [
                binary,
                "-hide_banner",
                "-loglevel",
                "error",
                "-protocol_whitelist",
                "pipe",
                "-f",
                fmt,
                "-i",
                "pipe:0",
                "-vn",
                "-ac",
                "1",
                "-ar",
                "16000",
                "-t",
                "8.1",
                "-f",
                "s16le",
                "pipe:1",
            ],
            input=data,
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            timeout=10,
            check=True,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        ).stdout
    except (OSError, subprocess.SubprocessError) as err:
        raise HomeAssistantError("FFmpeg kon het audiofragment niet omzetten") from err
    if not pcm or len(pcm) > MAX_SAMPLES * 2:
        raise HomeAssistantError("Gebruik een aankondiging van maximaal 8 seconden")
    buffer = io.BytesIO()
    with wave.open(buffer, "wb") as stream:
        stream.setparams((1, 2, 16000, 0, "NONE", ""))
        stream.writeframes(pcm)
    return buffer.getvalue()


async def play_clip(api, data: bytes) -> None:
    """Offer one WAV, on the interface facing the display, for one request."""
    loop = asyncio.get_running_loop()
    host = URL(api.base_url).host
    info = await loop.getaddrinfo(
        host, 80, family=socket.AF_INET, type=socket.SOCK_DGRAM
    )
    peer = info[0][4][0]
    address = ipaddress.IPv4Address(peer)
    if not (
        address.is_loopback
        or any(
            address in ipaddress.ip_network(net)
            for net in ("10.0.0.0/8", "192.168.0.0/16", "172.16.0.0/12")
        )
    ):
        raise HomeAssistantError("Audio vereist een lokaal displayadres")
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as route:
        route.connect((peer, 80))
        interface = route.getsockname()[0]
    path = "/" + secrets.token_urlsafe(24) + ".wav"
    served = False

    async def get_clip(request):
        nonlocal served
        if served or request.remote != peer:
            raise web.HTTPNotFound()
        served = True
        return web.Response(
            body=data, content_type="audio/wav", headers={"Cache-Control": "no-store"}
        )

    app = web.Application()
    app.router.add_get(path, get_clip, allow_head=False)
    runner = web.AppRunner(app, access_log=None, shutdown_timeout=1)
    await runner.setup()
    try:
        await web.TCPSite(runner, interface, 0).start()
        port = runner.addresses[0][1]
        async with asyncio.timeout(12):
            await api.async_play_audio_url(
                f"http://{interface}:{port}{path}", "audio/wav"
            )
        if not served:
            raise HomeAssistantError("Display heeft het audiofragment niet opgehaald")
    finally:
        await runner.cleanup()
