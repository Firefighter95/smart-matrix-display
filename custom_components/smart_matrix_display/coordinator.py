"""Polling coordinator for Smart Matrix Display devices."""

from __future__ import annotations

import inspect
import logging
from datetime import timedelta
from time import monotonic
from typing import Any

from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import ConfigEntryAuthFailed
from homeassistant.helpers.update_coordinator import DataUpdateCoordinator, UpdateFailed

from .api import SmartMatrixApiClient, SmartMatrixApiError, SmartMatrixAuthError
from .const import DEFAULT_SCAN_INTERVAL, DOMAIN
from .layout_switches import layout_switches

_LOGGER = logging.getLogger(__name__)


class SmartMatrixCoordinator(DataUpdateCoordinator[dict[str, Any]]):
    """Retrieve device status on a shared interval for all entities."""

    def __init__(
        self, hass: HomeAssistant, api: SmartMatrixApiClient, entry: ConfigEntry
    ) -> None:
        self.api = api
        self._last_full_poll = 0.0
        super().__init__(
            hass,
            _LOGGER,
            name=f"{DOMAIN}_{entry.title}",
            update_method=self._async_update_data,
            update_interval=timedelta(seconds=DEFAULT_SCAN_INTERVAL),
            **({"config_entry": entry} if "config_entry" in inspect.signature(DataUpdateCoordinator.__init__).parameters else {}),
        )

    async def _async_update_data(self) -> dict[str, Any]:
        try:
            status = await self.api.async_get_status()
            previous = self.data or {}
            previous_uptime = previous.get("uptime")
            current_uptime = status.get("uptime")
            status["_device_rebooted"] = (
                isinstance(previous_uptime, (int, float))
                and isinstance(current_uptime, (int, float))
                and current_uptime < previous_uptime
            )
            self.update_interval = timedelta(seconds=3 if status.get("active_event_ids") else DEFAULT_SCAN_INTERVAL)
            # Status alone contains event IDs; only reload metadata/weather/audio every
            # normal interval, or after a reboot, even during a long held event.
            if previous and status.get("active_event_ids") and not status["_device_rebooted"] and monotonic() - self._last_full_poll < DEFAULT_SCAN_INTERVAL:
                for key in ("layouts", "layout_switches", "profiles", "weather", "audio", "active_layout", "profile"):
                    if key in previous:
                        status.setdefault(key, previous[key])
                return status
            try:
                status["weather"] = await self.api.async_get_weather()
            except SmartMatrixAuthError:
                raise
            except SmartMatrixApiError:
                # Older firmware may not expose this endpoint yet.
                status.setdefault("weather", {})
            # Keep configuration-backed controls readable even on firmware
            # versions that do not yet expose the richer runtime status.
            try:
                config = await self.api.async_get_config()
            except SmartMatrixAuthError:
                raise
            except SmartMatrixApiError:
                config = {"profiles": []}
                for key in ("layouts", "profiles", "layout_switches"):
                    if key in previous:
                        status[key] = previous[key]
            try:
                status["audio"] = await self.api.async_get_audio_status()
            except SmartMatrixAuthError:
                raise
            except SmartMatrixApiError:
                # Keep older firmware compatible with the HACS integration.
                status.setdefault("audio", {"available": False, "state": "IDLE"})
            layouts = config.get("layouts", [])
            status.setdefault("layout_switches", layout_switches(layouts) if isinstance(layouts, list) else {})
            profiles = config.get("profiles", [])
            status.setdefault(
                "layouts",
                [item.get("id") for item in layouts if isinstance(item, dict) and item.get("id")],
            )
            status.setdefault("active_layout", config.get("activeLayoutId") or config.get("clock", {}).get("layout"))
            status.setdefault(
                "profiles",
                [item.get("id") for item in profiles if isinstance(item, dict) and item.get("id")],
            )
            status.setdefault("profile", config.get("activeProfileId", "normal"))
            self._last_full_poll = monotonic()
            return status
        except SmartMatrixAuthError as err:
            raise ConfigEntryAuthFailed("The display requires a valid API token") from err
        except SmartMatrixApiError as err:
            raise UpdateFailed(str(err)) from err
