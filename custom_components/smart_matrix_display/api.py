"""Async local API client for Smart Matrix Display devices."""

from __future__ import annotations

import asyncio
from collections.abc import Mapping
from typing import Any

from aiohttp import ClientSession

from .const import DEFAULT_TIMEOUT


class SmartMatrixApiError(Exception):
    """Raised when a Smart Matrix Display API request fails."""


class SmartMatrixAuthError(SmartMatrixApiError):
    """Raised when the device requires a different API credential."""


class SmartMatrixApiClient:
    """Small dependency-free client for the versioned ESP32 REST API."""

    def __init__(
        self,
        session: ClientSession,
        host: str,
        port: int,
        token: str | None = None,
        timeout: int = DEFAULT_TIMEOUT,
    ) -> None:
        self._session = session
        self._base_url = f"http://{host.strip().rstrip('/')}:{port}"
        self._token = token or ""
        self._timeout = timeout

    @property
    def base_url(self) -> str:
        """Return the configured device URL."""

        return self._base_url

    async def _request(
        self,
        method: str,
        path: str,
        payload: Mapping[str, Any] | None = None,
    ) -> dict[str, Any]:
        headers = {"Accept": "application/json"}
        if self._token:
            headers["X-Smart-Matrix-Token"] = self._token

        try:
            async with (
                asyncio.timeout(self._timeout),
                self._session.request(
                    method,
                    f"{self._base_url}{path}",
                    json=payload,
                    headers=headers,
                ) as response,
            ):
                body = await response.json(content_type=None)
                if response.status == 401:
                    raise SmartMatrixAuthError("The display requires a valid API token")
                if response.status >= 400:
                    detail = body.get("error", {}) if isinstance(body, dict) else {}
                    message = (
                        detail.get("message") if isinstance(detail, dict) else None
                    )
                    raise SmartMatrixApiError(
                        message or f"Device returned HTTP {response.status}"
                    )
                if path == "/api/v1/events/history" and isinstance(body, list):
                    return body
                if not isinstance(body, dict):
                    raise SmartMatrixApiError("Device returned an invalid JSON object")
                if body.get("ok") is False:
                    detail = body.get("error", {})
                    message = (
                        detail.get("message") if isinstance(detail, dict) else None
                    )
                    raise SmartMatrixApiError(message or "Device rejected the request")
                data = body.get("data")
                return data if isinstance(data, dict) else body
        except SmartMatrixApiError:
            raise
        except Exception as err:
            raise SmartMatrixApiError(str(err)) from err

    async def async_get_status(self) -> dict[str, Any]:
        """Fetch current device status."""

        return await self._request("GET", "/api/v1/status")

    async def async_get_audio_status(self) -> dict[str, Any]:
        """Fetch live microphone, speaker and Assist hardware status."""

        return await self._request("GET", "/api/v1/audio")

    async def async_get_weather(self) -> dict[str, Any]:
        """Fetch the latest weather snapshot currently shown by the device."""

        return await self._request("GET", "/api/v1/weather")

    async def async_start_audio_capture(self) -> dict[str, Any]:
        """Start live microphone capture for hardware validation."""

        return await self._request("POST", "/api/v1/audio/assist/start")

    async def async_stop_audio_capture(self) -> dict[str, Any]:
        """Stop live microphone capture."""

        return await self._request("POST", "/api/v1/audio/assist/stop")

    async def async_audio_test(self) -> dict[str, Any]:
        """Play the short onboard speaker test tone."""

        return await self._request("POST", "/api/v1/audio/test")

    async def async_set_volume(self, volume: int) -> dict[str, Any]:
        """Set the speaker volume percentage."""

        return await self._request(
            "PUT", "/api/v1/audio/volume", {"volume": volume}
        )

    async def async_play_audio_url(
        self, url: str, content_type: str = "audio/mpeg"
    ) -> dict[str, Any]:
        """Stream a Home Assistant media-source URL through the device speaker."""

        return await self._request(
            "POST",
            "/api/v1/audio/play-url",
            {"url": url, "contentType": content_type},
        )

    async def async_stop_audio_playback(self) -> dict[str, Any]:
        """Stop current speaker playback."""

        return await self._request("POST", "/api/v1/audio/playback/stop")

    async def async_get_config(self) -> dict[str, Any]:
        """Fetch persisted device configuration."""

        return await self._request("GET", "/api/v1/config")

    async def async_send_message(self, payload: Mapping[str, Any]) -> dict[str, Any]:
        """Show a message on the display."""

        return await self._request("POST", "/api/v1/message", payload)

    async def async_send_event(self, payload: Mapping[str, Any]) -> dict[str, Any]:
        """Send a structured event to the shared event engine."""

        return await self._request("POST", "/api/v1/events", payload)

    async def async_show_layout(self, payload: Mapping[str, Any]) -> dict[str, Any]:
        """Activate a saved layout with an event payload."""

        return await self._request("POST", "/api/v1/layouts/show", payload)

    async def async_cancel_event(self, event_id: str) -> dict[str, Any]:
        """Cancel one held or queued event without disturbing other notifications."""
        return await self._request("POST", "/api/v1/events/cancel", {"id": event_id})

    async def async_update_layout_sensors(self, event_id: str, values: Mapping[str, str]) -> dict[str, Any]:
        """Refresh only sensor values, preserving event timing and priority."""
        return await self._request("POST", "/api/v1/events/sensors", {"id": event_id, "values": values})

    async def async_send_weather(self, payload: Mapping[str, Any]) -> dict[str, Any]:
        """Send a normalized Home Assistant weather snapshot."""

        return await self._request("PUT", "/api/v1/weather", payload)

    async def async_clear_display(self) -> dict[str, Any]:
        """Clear the active message and return to the clock."""

        return await self._request("POST", "/api/v1/clear")

    async def async_skip_event(self) -> dict[str, Any]:
        """Skip the active event and continue the queue."""

        return await self._request("POST", "/api/v1/events/skip")

    async def async_set_brightness(self, brightness: int) -> dict[str, Any]:
        """Set the manual display brightness."""

        return await self._request("PUT", "/api/v1/brightness", {"brightness": brightness})

    async def async_set_profile(self, profile_id: str) -> dict[str, Any]:
        """Activate a display profile."""

        return await self._request("PUT", "/api/v1/profile", {"profile_id": profile_id})

    async def async_set_layout(self, layout_id: str) -> dict[str, Any]:
        """Select the idle layout."""

        return await self._request("PUT", "/api/v1/layout", {"layout_id": layout_id})

    async def async_set_power(self, enabled: bool) -> dict[str, Any]:
        """Turn the display output on or off."""

        return await self._request("PUT", "/api/v1/power", {"enabled": enabled})

    async def async_get_event_history(self) -> list[dict[str, Any]]:
        """Fetch bounded event history."""

        return await self._request("GET", "/api/v1/events/history")

    async def async_restart(self) -> dict[str, Any]:
        """Ask the device to restart."""

        return await self._request("POST", "/api/v1/restart")
