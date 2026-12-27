"""Home Assistant integration for Smart Matrix Display devices."""

from __future__ import annotations

import asyncio
import logging
from collections.abc import Iterable
from typing import Any

import voluptuous as vol
from homeassistant.config_entries import ConfigEntry
from homeassistant.const import ATTR_DEVICE_ID
from homeassistant.core import HomeAssistant, ServiceCall, callback
from homeassistant.exceptions import (
    ConfigEntryNotReady,
    HomeAssistantError,
    ServiceValidationError,
)
from homeassistant.helpers import config_validation as cv
from homeassistant.helpers import device_registry as dr
from homeassistant.helpers.aiohttp_client import async_get_clientsession
from homeassistant.helpers.event import async_track_state_change_event
from homeassistant.helpers.update_coordinator import UpdateFailed

from .api import SmartMatrixApiClient
from .const import (
    ALIGNMENTS,
    ATTR_ALIGNMENT,
    ATTR_BRIGHTNESS,
    ATTR_CAPCODE,
    ATTR_COLOR,
    ATTR_DISCIPLINE,
    ATTR_DURATION,
    ATTR_ENABLED,
    ATTR_EVENT_TYPE,
    ATTR_GESPREKSGROEP,
    ATTR_INCIDENT_ID,
    ATTR_INCIDENT_TYPE,
    ATTR_LAYOUT_ID,
    ATTR_LOCATION,
    ATTR_MESSAGE,
    ATTR_PAYLOAD,
    ATTR_PLACE,
    ATTR_PRIORITY,
    ATTR_PROFILE_ID,
    ATTR_REGION,
    ATTR_SOURCE,
    ATTR_STREET,
    ATTR_TITLE,
    ATTR_UNITS,
    ATTR_VEHICLE_NUMBERS,
    ATTR_WEATHER_ENTITY,
    CONF_HOST,
    CONF_PORT,
    CONF_TOKEN,
    CONF_WEATHER_ENTITY,
    DOMAIN,
    PLATFORMS,
    SERVICE_AUDIO_START,
    SERVICE_AUDIO_STOP,
    SERVICE_AUDIO_TEST,
    SERVICE_CLEAR,
    SERVICE_CLEAR_DISPLAY,
    SERVICE_RESTART,
    SERVICE_SEND_ALERT,
    SERVICE_SEND_MESSAGE,
    SERVICE_SEND_P2000,
    SERVICE_SEND_WEATHER,
    SERVICE_SET_BRIGHTNESS,
    SERVICE_SET_LAYOUT,
    SERVICE_SET_POWER,
    SERVICE_SET_PROFILE,
    SERVICE_SHOW_EVENT,
    SERVICE_SHOW_LAYOUT,
    SERVICE_SHOW_MESSAGE,
    SERVICE_SKIP_EVENT,
    WEATHER_SENSOR_FIELDS,
)
from .coordinator import SmartMatrixCoordinator
from .weather import async_send_weather_state

_LOGGER = logging.getLogger(__name__)

def _targeted_schema(fields: dict[Any, Any]) -> vol.Schema:
    """Accept target.device_id mirrored into service data by HA's editor."""

    return vol.Schema({
        **fields,
        vol.Optional(ATTR_DEVICE_ID): vol.Any(cv.string, [cv.string]),
    })


MESSAGE_SCHEMA = _targeted_schema(
    {
        vol.Required(ATTR_MESSAGE): cv.string,
        vol.Optional(ATTR_TITLE, default=""): cv.string,
        vol.Optional(ATTR_DURATION, default=20): vol.All(
            vol.Coerce(int), vol.Range(min=1, max=86400)
        ),
        vol.Optional(ATTR_COLOR, default="#00FF00"): cv.string,
        vol.Optional(ATTR_ALIGNMENT, default="center"): vol.In(ALIGNMENTS),
        vol.Optional(ATTR_PRIORITY, default=50): vol.All(
            vol.Coerce(int), vol.Range(min=0, max=100)
        ),
    }
)

WEATHER_SCHEMA = _targeted_schema(
    {
        vol.Optional(ATTR_WEATHER_ENTITY): cv.entity_id,
    }
)

P2000_SCHEMA = _targeted_schema(
    {
        vol.Required(ATTR_MESSAGE): cv.string,
        vol.Optional(ATTR_TITLE, default="P2000"): cv.string,
        vol.Optional(ATTR_LOCATION, default=""): cv.string,
        vol.Optional(ATTR_CAPCODE, default=""): cv.string,
        vol.Optional(ATTR_DISCIPLINE, default=""): cv.string,
        vol.Optional(ATTR_GESPREKSGROEP, default=""): cv.string,
        vol.Optional(ATTR_INCIDENT_TYPE, default=""): cv.string,
        vol.Optional(ATTR_STREET, default=""): cv.string,
        vol.Optional(ATTR_PLACE, default=""): cv.string,
        vol.Optional(ATTR_REGION, default=""): cv.string,
        vol.Optional(ATTR_UNITS, default=""): cv.string,
        vol.Optional(ATTR_VEHICLE_NUMBERS, default=""): cv.string,
        vol.Optional(ATTR_INCIDENT_ID, default=""): cv.string,
        vol.Optional(ATTR_LAYOUT_ID): cv.string,
        vol.Optional(ATTR_DURATION, default=30): vol.All(
            vol.Coerce(int), vol.Range(min=1, max=86400)
        ),
        vol.Optional(ATTR_COLOR, default="#FF3B30"): cv.string,
        vol.Optional(ATTR_ALIGNMENT, default="left"): vol.In(ALIGNMENTS),
        vol.Optional(ATTR_PRIORITY, default=90): vol.All(
            vol.Coerce(int), vol.Range(min=0, max=100)
        ),
    }
)

ALERT_SCHEMA = _targeted_schema(
    {
        vol.Required(ATTR_MESSAGE): cv.string,
        vol.Optional(ATTR_TITLE, default="ALERT"): cv.string,
        vol.Optional(ATTR_LAYOUT_ID): cv.string,
        vol.Optional(ATTR_DURATION, default=20): vol.All(vol.Coerce(int), vol.Range(min=1, max=86400)),
        vol.Optional(ATTR_COLOR, default="#FF3B30"): cv.string,
        vol.Optional(ATTR_PRIORITY, default=75): vol.All(vol.Coerce(int), vol.Range(min=0, max=100)),
        vol.Optional(ATTR_PAYLOAD, default={}): vol.All(dict, vol.Length(max=64)),
    }
)

EVENT_SCHEMA = _targeted_schema(
    {
        vol.Optional(ATTR_SOURCE, default="home_assistant"): vol.In(("portal", "home_assistant", "p2000", "system", "timer", "weather", "api")),
        vol.Optional(ATTR_EVENT_TYPE, default="message"): vol.All(cv.string, vol.Length(min=1, max=64)),
        vol.Optional(ATTR_LAYOUT_ID): cv.string,
        vol.Optional(ATTR_DURATION, default=20): vol.All(vol.Coerce(int), vol.Range(min=1, max=86400)),
        vol.Optional(ATTR_PRIORITY, default=50): vol.All(vol.Coerce(int), vol.Range(min=0, max=100)),
        vol.Optional(ATTR_PAYLOAD, default={}): vol.All(dict, vol.Length(max=64)),
    }
)

LAYOUT_SCHEMA = _targeted_schema(
    {
        vol.Required(ATTR_LAYOUT_ID): cv.string,
        vol.Optional(ATTR_DURATION, default=20): vol.All(vol.Coerce(int), vol.Range(min=1, max=86400)),
        vol.Optional(ATTR_PRIORITY, default=50): vol.All(vol.Coerce(int), vol.Range(min=0, max=100)),
        vol.Optional(ATTR_PAYLOAD, default={}): vol.All(dict, vol.Length(max=64)),
    }
)

BRIGHTNESS_SCHEMA = _targeted_schema({vol.Required(ATTR_BRIGHTNESS): vol.All(vol.Coerce(int), vol.Range(min=0, max=100))})
PROFILE_SCHEMA = _targeted_schema({vol.Required(ATTR_PROFILE_ID): vol.All(cv.string, vol.Length(min=1, max=32))})
POWER_SCHEMA = _targeted_schema({vol.Required(ATTR_ENABLED): cv.boolean})
LAYOUT_SELECT_SCHEMA = _targeted_schema({vol.Required(ATTR_LAYOUT_ID): vol.All(cv.string, vol.Length(min=1, max=64))})


def _as_list(value: Any) -> list[str]:
    if value is None:
        return []
    return [value] if isinstance(value, str) else list(value)


def _target_runtimes(hass: HomeAssistant, call: ServiceCall) -> list[dict[str, Any]]:
    # ServiceCall.target is not exposed by every supported HA core version.
    # Newer action-editor calls may instead mirror device_id into call.data.
    targets = getattr(call, "target", None) or {}
    target_device_ids = set(_as_list(targets.get(ATTR_DEVICE_ID)))
    if not target_device_ids:
        target_device_ids = set(_as_list(call.data.get(ATTR_DEVICE_ID)))
    if not target_device_ids:
        raise ServiceValidationError("Select at least one Smart Matrix Display device")

    registry = dr.async_get(hass)
    runtimes: list[dict[str, Any]] = []
    for runtime in hass.data.get(DOMAIN, {}).values():
        device = registry.async_get_device(identifiers={(DOMAIN, runtime["device_id"])})
        if device and device.id in target_device_ids:
            runtimes.append(runtime)
    if not runtimes:
        raise ServiceValidationError(
            "No configured Smart Matrix Display matched the target"
        )
    return runtimes


def _device_payload(call: ServiceCall) -> dict[str, Any]:
    """Remove a mirrored target field before sending data to the device."""

    return {key: value for key, value in call.data.items() if key != ATTR_DEVICE_ID}


async def _call_all(
    runtimes: Iterable[dict[str, Any]], method: str, *args: Any
) -> None:
    results = await asyncio.gather(
        *(getattr(runtime["api"], method)(*args) for runtime in runtimes),
        return_exceptions=True,
    )
    errors = [result for result in results if isinstance(result, Exception)]
    if errors:
        raise HomeAssistantError(
            "Smart Matrix Display: een of meer apparaten hebben de opdracht geweigerd of zijn niet bereikbaar"
        ) from errors[0]


async def _push_weather_targets(
    hass: HomeAssistant, runtimes: Iterable[dict[str, Any]], entity_override: str | None
) -> None:
    tasks = []
    for runtime in runtimes:
        entity_id = entity_override or runtime.get("weather_entity")
        if not entity_id:
            raise ServiceValidationError(
                f"No weather entity is configured for {runtime['name']}"
            )
        tasks.append(
            async_send_weather_state(
                hass,
                runtime,
                entity_id,
                runtime.get("weather_sensors"),
                raise_errors=True,
            )
        )
    results = await asyncio.gather(*tasks, return_exceptions=True)
    errors = [result for result in results if isinstance(result, Exception)]
    if errors:
        raise HomeAssistantError(
            "One or more weather snapshots could not be sent"
        ) from errors[0]


def _setup_weather_listener(hass: HomeAssistant, runtime: dict[str, Any], entity_id: str) -> None:
    """Forward changes from the selected HA weather entity to this display."""

    @callback
    def handle_weather_change(_event: Any) -> None:
        hass.async_create_task(
            async_send_weather_state(
                hass, runtime, entity_id, runtime.get("weather_sensors")
            )
        )

    watched_entities = [entity_id, *runtime.get("weather_sensors", {}).values()]
    runtime["weather_unsub"] = async_track_state_change_event(
        hass, watched_entities, handle_weather_change
    )
    hass.async_create_task(
        async_send_weather_state(hass, runtime, entity_id, runtime.get("weather_sensors"))
    )


def _setup_device_reboot_listener(
    hass: HomeAssistant, runtime: dict[str, Any]
) -> None:
    """Restore the HA weather snapshot after the display itself reboots."""

    @callback
    def handle_device_update() -> None:
        coordinator_data = runtime["coordinator"].data or {}
        entity_id = runtime.get("weather_entity")
        if not coordinator_data.get("_device_rebooted") or not entity_id:
            return
        hass.async_create_task(
            async_send_weather_state(
                hass, runtime, entity_id, runtime.get("weather_sensors")
            )
        )

    runtime["reboot_unsub"] = runtime["coordinator"].async_add_listener(
        handle_device_update
    )


async def async_setup(hass: HomeAssistant, config: dict[str, Any]) -> bool:
    """Register integration services once."""

    if not hass.services.has_service(DOMAIN, SERVICE_SEND_MESSAGE):

        async def handle_send_message(call: ServiceCall) -> None:
            await _call_all(
                _target_runtimes(hass, call),
                "async_send_message",
                _device_payload(call),
            )

        async def handle_clear_display(call: ServiceCall) -> None:
            await _call_all(_target_runtimes(hass, call), "async_clear_display")

        async def handle_restart(call: ServiceCall) -> None:
            await _call_all(_target_runtimes(hass, call), "async_restart")

        async def handle_send_weather(call: ServiceCall) -> None:
            await _push_weather_targets(
                hass,
                _target_runtimes(hass, call),
                call.data.get(ATTR_WEATHER_ENTITY),
            )

        async def handle_send_p2000(call: ServiceCall) -> None:
            location = call.data.get(ATTR_LOCATION, "").strip()
            message = call.data[ATTR_MESSAGE].strip()
            if location:
                message = f"{location}\n{message}"
            payload = _device_payload(call)
            payload[ATTR_MESSAGE] = message
            if payload.get(ATTR_INCIDENT_TYPE):
                payload["incidentType"] = payload.pop(ATTR_INCIDENT_TYPE)
            if payload.get(ATTR_GESPREKSGROEP):
                payload["group"] = payload[ATTR_GESPREKSGROEP]
            if payload.get(ATTR_VEHICLE_NUMBERS):
                payload["vehicleNumbers"] = payload[ATTR_VEHICLE_NUMBERS]
            elif payload.get(ATTR_UNITS):
                payload["vehicleNumbers"] = payload[ATTR_UNITS]
            event = {
                "source": "p2000",
                "type": "dispatch",
                "layoutId": payload.pop(ATTR_LAYOUT_ID, None),
                "duration": payload.pop(ATTR_DURATION, 30),
                "priority": payload.pop(ATTR_PRIORITY, 90),
                "payload": payload,
            }
            await _call_all(_target_runtimes(hass, call), "async_send_event", event)

        async def handle_send_alert(call: ServiceCall) -> None:
            payload = _device_payload(call)
            event = {
                "source": "home_assistant",
                "type": "alert",
                "layoutId": payload.pop(ATTR_LAYOUT_ID, None),
                "duration": payload.pop(ATTR_DURATION, 20),
                "priority": payload.pop(ATTR_PRIORITY, 75),
                "payload": {**payload, **payload.pop(ATTR_PAYLOAD, {})},
            }
            await _call_all(_target_runtimes(hass, call), "async_send_event", event)

        async def handle_show_message(call: ServiceCall) -> None:
            await _call_all(_target_runtimes(hass, call), "async_send_message", _device_payload(call))

        async def handle_show_layout(call: ServiceCall) -> None:
            payload = {key: value for key, value in _device_payload(call).items() if key != ATTR_PAYLOAD}
            payload[ATTR_PAYLOAD] = call.data.get(ATTR_PAYLOAD, {})
            await _call_all(_target_runtimes(hass, call), "async_show_layout", payload)

        async def handle_show_event(call: ServiceCall) -> None:
            payload = {key: value for key, value in _device_payload(call).items() if key not in {ATTR_SOURCE, ATTR_EVENT_TYPE, ATTR_PAYLOAD}}
            if ATTR_LAYOUT_ID in payload:
                payload["layoutId"] = payload.pop(ATTR_LAYOUT_ID)
            payload.update({"source": call.data[ATTR_SOURCE], "type": call.data[ATTR_EVENT_TYPE], "payload": call.data.get(ATTR_PAYLOAD, {})})
            await _call_all(_target_runtimes(hass, call), "async_send_event", payload)

        async def handle_set_brightness(call: ServiceCall) -> None:
            await _call_all(_target_runtimes(hass, call), "async_set_brightness", call.data[ATTR_BRIGHTNESS])

        async def handle_set_power(call: ServiceCall) -> None:
            await _call_all(_target_runtimes(hass, call), "async_set_power", call.data[ATTR_ENABLED])

        async def handle_set_layout(call: ServiceCall) -> None:
            await _call_all(_target_runtimes(hass, call), "async_set_layout", call.data[ATTR_LAYOUT_ID])

        async def handle_set_profile(call: ServiceCall) -> None:
            await _call_all(_target_runtimes(hass, call), "async_set_profile", call.data[ATTR_PROFILE_ID])

        async def handle_skip_event(call: ServiceCall) -> None:
            await _call_all(_target_runtimes(hass, call), "async_skip_event")

        async def handle_audio_start(call: ServiceCall) -> None:
            await _call_all(_target_runtimes(hass, call), "async_start_audio_capture")

        async def handle_audio_stop(call: ServiceCall) -> None:
            await _call_all(_target_runtimes(hass, call), "async_stop_audio_capture")

        async def handle_audio_test(call: ServiceCall) -> None:
            await _call_all(_target_runtimes(hass, call), "async_audio_test")

        hass.services.async_register(
            DOMAIN,
            SERVICE_SEND_MESSAGE,
            handle_send_message,
            schema=MESSAGE_SCHEMA,
        )
        hass.services.async_register(
            DOMAIN, SERVICE_CLEAR_DISPLAY, handle_clear_display
        )
        hass.services.async_register(DOMAIN, SERVICE_RESTART, handle_restart)
        hass.services.async_register(
            DOMAIN,
            SERVICE_SEND_WEATHER,
            handle_send_weather,
            schema=WEATHER_SCHEMA,
        )
        hass.services.async_register(
            DOMAIN,
            SERVICE_SEND_P2000,
            handle_send_p2000,
            schema=P2000_SCHEMA,
        )
        hass.services.async_register(DOMAIN, SERVICE_SEND_ALERT, handle_send_alert, schema=ALERT_SCHEMA)
        hass.services.async_register(DOMAIN, SERVICE_SHOW_MESSAGE, handle_show_message, schema=MESSAGE_SCHEMA)
        hass.services.async_register(DOMAIN, SERVICE_SHOW_LAYOUT, handle_show_layout, schema=LAYOUT_SCHEMA)
        hass.services.async_register(DOMAIN, SERVICE_SHOW_EVENT, handle_show_event, schema=EVENT_SCHEMA)
        hass.services.async_register(DOMAIN, SERVICE_CLEAR, handle_clear_display)
        hass.services.async_register(DOMAIN, SERVICE_SET_BRIGHTNESS, handle_set_brightness, schema=BRIGHTNESS_SCHEMA)
        hass.services.async_register(DOMAIN, SERVICE_SET_POWER, handle_set_power, schema=POWER_SCHEMA)
        hass.services.async_register(DOMAIN, SERVICE_SET_LAYOUT, handle_set_layout, schema=LAYOUT_SELECT_SCHEMA)
        hass.services.async_register(DOMAIN, SERVICE_SET_PROFILE, handle_set_profile, schema=PROFILE_SCHEMA)
        hass.services.async_register(DOMAIN, SERVICE_SKIP_EVENT, handle_skip_event)
        hass.services.async_register(DOMAIN, SERVICE_AUDIO_START, handle_audio_start)
        hass.services.async_register(DOMAIN, SERVICE_AUDIO_STOP, handle_audio_stop)
        hass.services.async_register(DOMAIN, SERVICE_AUDIO_TEST, handle_audio_test)
    return True


async def async_setup_entry(hass: HomeAssistant, entry: ConfigEntry) -> bool:
    """Set up one display from a config entry."""

    api = SmartMatrixApiClient(
        async_get_clientsession(hass),
        entry.data[CONF_HOST],
        entry.data[CONF_PORT],
        entry.data.get(CONF_TOKEN),
    )
    coordinator = SmartMatrixCoordinator(hass, api, entry.title)
    try:
        await coordinator.async_config_entry_first_refresh()
    except UpdateFailed as err:
        raise ConfigEntryNotReady from err
    status = coordinator.data or {}
    device_id = str(status.get("device_id") or entry.unique_id or entry.entry_id)
    hass.data.setdefault(DOMAIN, {})[entry.entry_id] = {
        "api": api,
        "coordinator": coordinator,
        "device_id": device_id,
        "name": entry.title,
        "weather_entity": entry.data.get(CONF_WEATHER_ENTITY),
        "weather_sensors": {
            field: entry.data[key]
            for field, key in WEATHER_SENSOR_FIELDS.items()
            if entry.data.get(key)
        },
        "logger": _LOGGER,
    }
    if entry.data.get(CONF_WEATHER_ENTITY):
        _setup_weather_listener(
            hass, hass.data[DOMAIN][entry.entry_id], entry.data[CONF_WEATHER_ENTITY]
        )
    _setup_device_reboot_listener(hass, hass.data[DOMAIN][entry.entry_id])
    await hass.config_entries.async_forward_entry_setups(entry, PLATFORMS)
    return True


async def async_unload_entry(hass: HomeAssistant, entry: ConfigEntry) -> bool:
    """Unload one display config entry."""

    unloaded = await hass.config_entries.async_unload_platforms(entry, PLATFORMS)
    if unloaded:
        runtime = hass.data.get(DOMAIN, {}).get(entry.entry_id)
        if runtime and runtime.get("weather_unsub"):
            runtime["weather_unsub"]()
        if runtime and runtime.get("reboot_unsub"):
            runtime["reboot_unsub"]()
        hass.data.get(DOMAIN, {}).pop(entry.entry_id, None)
    return unloaded
