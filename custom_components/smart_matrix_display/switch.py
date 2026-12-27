"""Power switch for Smart Matrix Display."""

from __future__ import annotations

import asyncio
import logging
from contextlib import suppress

from homeassistant.components.switch import SwitchEntity, SwitchEntityDescription
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant, callback
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers.entity_platform import AddEntitiesCallback
from homeassistant.helpers.event import async_track_state_change_event

from .api import SmartMatrixApiError
from .const import DOMAIN
from .entity import SmartMatrixEntity
from .layout_switches import resolve_payload

_LOGGER = logging.getLogger(__name__)


async def async_setup_entry(
    hass: HomeAssistant, entry: ConfigEntry, async_add_entities: AddEntitiesCallback
) -> None:
    runtime = hass.data[DOMAIN][entry.entry_id]
    async_add_entities(
        [
            SmartMatrixPowerSwitch(
                runtime["coordinator"],
                runtime["api"],
                runtime["device_id"],
                runtime["name"],
            )
        ]
    )
    coordinator = runtime["coordinator"]
    known: set[str] = set()

    @callback
    def discover_layouts() -> None:
        data = coordinator.data or {}
        if not data.get("event_queue_version"):
            return
        entities = []
        for layout_id, spec in data.get("layout_switches", {}).items():
            if layout_id in known:
                continue
            known.add(layout_id)
            entities.append(
                SmartMatrixLayoutSwitch(
                    coordinator,
                    runtime["api"],
                    runtime["device_id"],
                    runtime["name"],
                    layout_id,
                    spec["name"],
                    entry.data.get("layout_sensors", []),
                )
            )
        if entities:
            async_add_entities(entities)

    discover_layouts()
    entry.async_on_unload(coordinator.async_add_listener(discover_layouts))


class SmartMatrixPowerSwitch(SmartMatrixEntity, SwitchEntity):
    """Display output power state."""

    entity_description = SwitchEntityDescription(
        key="display_power", translation_key="display_power"
    )

    def __init__(self, coordinator, api, device_id: str, name: str) -> None:
        super().__init__(coordinator, device_id, name)
        self._api = api
        self.entity_description = type(self).entity_description
        self._attr_unique_id = f"{device_id}_display_power"

    @property
    def is_on(self) -> bool:
        return bool((self.coordinator.data or {}).get("display_enabled", False))

    async def async_turn_on(self, **kwargs) -> None:
        await self._api.async_set_power(True)
        await self.coordinator.async_request_refresh()

    async def async_turn_off(self, **kwargs) -> None:
        await self._api.async_set_power(False)
        await self.coordinator.async_request_refresh()


class SmartMatrixLayoutSwitch(SmartMatrixEntity, SwitchEntity):
    """Show or cancel exactly one saved layout event, without HA templates."""

    def __init__(
        self,
        coordinator,
        api,
        device_id: str,
        name: str,
        layout_id: str,
        layout_name: str,
        allowed=(),
    ) -> None:
        self._allowed = frozenset(allowed)
        self._binding_task = None
        self._binding_dirty = False
        super().__init__(coordinator, device_id, name)
        self._api = api
        self._layout_id = layout_id
        self._event_id = f"ha-layout:{layout_id}"
        self.entity_description = SwitchEntityDescription(
            key=f"layout_{layout_id}",
            name=layout_name,
            icon="mdi:message-badge-outline",
        )
        self._attr_unique_id = f"{device_id}_layout_switch_{layout_id}"

    async def async_added_to_hass(self) -> None:
        await super().async_added_to_hass()
        if self._allowed:
            self.async_on_remove(
                async_track_state_change_event(
                    self.hass, self._allowed, self._sensor_changed
                )
            )

    async def async_will_remove_from_hass(self) -> None:
        if self._binding_task:
            self._binding_task.cancel()
            with suppress(asyncio.CancelledError):
                await self._binding_task
        await super().async_will_remove_from_hass()

    @callback
    def _sensor_changed(self, event) -> None:
        data = self.coordinator.data or {}
        spec = data.get("layout_switches", {}).get(self._layout_id, {})
        if (
            not self.is_on
            or not data.get("live_sensor_updates")
            or event.data.get("entity_id") not in self._allowed
            or event.data.get("entity_id") not in spec.get("bindings", {}).values()
        ):
            return
        self._binding_dirty = True
        if self._binding_task is None:
            self._binding_task = self.hass.async_create_task(self._refresh_sensors())

    async def _refresh_sensors(self) -> None:
        try:
            while self._binding_dirty:
                await asyncio.sleep(0.5)
                self._binding_dirty = False
                data = self.coordinator.data or {}
                spec = data.get("layout_switches", {}).get(self._layout_id)
                if (
                    not self.available
                    or not self.is_on
                    or not data.get("live_sensor_updates")
                    or not spec
                ):
                    return
                values = resolve_payload(spec, self.hass.states.get, self._allowed).get(
                    "sensors", {}
                )
                result = await self._api.async_update_layout_sensors(
                    self._event_id, values
                )
                if not result.get("updated"):
                    return
        except SmartMatrixApiError:
            _LOGGER.warning("Sensor values could not be refreshed for a display layout")
        finally:
            self._binding_task = None

    @property
    def available(self) -> bool:
        data = self.coordinator.data or {}
        return (
            super().available
            and bool(data.get("event_queue_version"))
            and self._layout_id in data.get("layout_switches", {})
        )

    @property
    def is_on(self) -> bool:
        return self._event_id in (self.coordinator.data or {}).get(
            "active_event_ids", []
        )

    @property
    def extra_state_attributes(self):
        data = self.coordinator.data or {}
        spec = data.get("layout_switches", {}).get(self._layout_id, {})
        active = data.get("active_event") or {}
        return {
            "layout_id": self._layout_id,
            "duration": spec.get("duration"),
            "priority": spec.get("priority"),
            "displaying": active.get("id") == self._event_id
            and data.get("mode") == "MESSAGE",
            "queued": self.is_on and active.get("id") != self._event_id,
        }

    async def async_turn_on(self, **kwargs) -> None:
        spec = (
            (self.coordinator.data or {})
            .get("layout_switches", {})
            .get(self._layout_id)
        )
        if not self.available or spec is None:
            raise HomeAssistantError("Layout is not available on the display")
        duration = spec["duration"]
        try:
            await self._api.async_show_layout(
                {
                    "layout_id": self._layout_id,
                    "id": self._event_id,
                    "hold": duration == 0,
                    "duration": duration or 20,
                    "priority": spec["priority"],
                    "payload": resolve_payload(
                        spec, self.hass.states.get, self._allowed
                    ),
                }
            )
            await self.coordinator.async_refresh()
        except SmartMatrixApiError as err:
            raise HomeAssistantError(str(err)) from err

    async def async_turn_off(self, **kwargs) -> None:
        try:
            await self._api.async_cancel_event(self._event_id)
            await self.coordinator.async_refresh()
        except SmartMatrixApiError as err:
            raise HomeAssistantError(str(err)) from err
