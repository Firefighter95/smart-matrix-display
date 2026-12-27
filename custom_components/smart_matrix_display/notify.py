"""Native Home Assistant notification entity for straightforward display messages."""

from __future__ import annotations

from homeassistant.components.notify import NotifyEntity, NotifyEntityFeature
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers.entity_platform import AddEntitiesCallback

from .api import SmartMatrixApiError
from .const import DOMAIN
from .entity import SmartMatrixEntity


async def async_setup_entry(hass: HomeAssistant, entry: ConfigEntry, async_add_entities: AddEntitiesCallback) -> None:
    runtime = hass.data[DOMAIN][entry.entry_id]
    async_add_entities([SmartMatrixNotify(runtime["coordinator"], runtime["api"], runtime["device_id"], runtime["name"])])


class SmartMatrixNotify(SmartMatrixEntity, NotifyEntity):
    """Send via the normal notify.send_message action; advanced services remain."""

    _attr_name = "Display"
    _attr_supported_features = NotifyEntityFeature.TITLE

    def __init__(self, coordinator, api, device_id: str, name: str) -> None:
        super().__init__(coordinator, device_id, name)
        self._api = api
        self._attr_unique_id = f"{device_id}_notify"

    async def async_send_message(self, message: str, title: str | None = None, **kwargs) -> None:
        try:
            await self._api.async_send_message({
                "message": message, "title": title or "", "duration": 20,
                "priority": 50, "color": "#F4F7FF", "alignment": "center",
            })
        except SmartMatrixApiError as err:
            raise HomeAssistantError(str(err)) from err
