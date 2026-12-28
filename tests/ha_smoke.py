"""Boot isolated HA Core and exercise notify through the HA service registry."""

import asyncio
import pathlib
import shutil
import sys
import tempfile
from types import MappingProxyType

from homeassistant import bootstrap, config_entries, core, loader
from homeassistant.helpers import entity_registry as er
from homeassistant.setup import async_setup_component


async def run(base):
    shutil.copytree(
        "custom_components/smart_matrix_display",
        base / "custom_components/smart_matrix_display",
    )
    sys.path.insert(0, str(base))
    hass = core.HomeAssistant(str(base))
    loader.async_setup(hass)
    hass.config.skip_pip = True
    hass.config_entries = config_entries.ConfigEntries(hass, {})
    try:
        assert await bootstrap.async_load_base_functionality(hass)
        from homeassistant import auth

        hass.auth = await auth.auth_manager_from_config(hass, [], [])
        await async_setup_component(hass, "network", {})
        from custom_components.smart_matrix_display import api

        calls = []
        active = []
        locked = False
        fixture_token = "a" * 64

        async def simulated(self, method, path, payload=None):
            if locked and self._token != fixture_token:
                raise api.SmartMatrixAuthError("API token required")
            if path.endswith("/config"):
                return {
                    "layouts": [
                        {
                            "id": "doorbell",
                            "name": "Deurbel",
                            "category": "home_assistant",
                            "elements": [
                                {
                                    "id": "reading",
                                    "dataSource": {
                                        "type": "home_assistant",
                                        "entityId": "sensor.matrix_test",
                                    },
                                }
                            ],
                        }
                    ]
                }
            if path.endswith("/status"):
                return {
                    "online": True,
                    "device_id": "test",
                    "event_queue_version": 1,
                    "active_event_ids": list(active),
                    "live_sensor_updates": True,
                }
            if method == "POST":
                calls.append((path, payload))
                if path == "/api/v1/layouts/show":
                    active.append(payload["id"])
                if path == "/api/v1/events/cancel" and payload["id"] in active:
                    active.remove(payload["id"])
                if path == "/api/v1/events/sensors":
                    return {"updated": payload["id"] in active}
            return {}

        api.SmartMatrixApiClient._request = simulated
        entry = config_entries.ConfigEntry(
            data={
                "host": "localhost",
                "port": 80,
                "layout_sensors": ["sensor.matrix_test"],
            },
            discovery_keys=MappingProxyType({}),
            domain="smart_matrix_display",
            version=1,
            minor_version=1,
            options={},
            source="user",
            subentries_data=[],
            title="Smart Matrix",
            unique_id="test",
        )
        await hass.config_entries.async_add(entry)
        await hass.async_block_till_done()
        print("Entry", entry.state)
        entities = er.async_entries_for_config_entry(er.async_get(hass), entry.entry_id)
        print(
            "Entities",
            len(entities),
            [
                (
                    e.entity_id,
                    hass.states.get(e.entity_id).state
                    if hass.states.get(e.entity_id)
                    else None,
                )
                for e in entities
                if e.domain in ("switch", "notify")
            ],
        )
        assert entry.state == config_entries.ConfigEntryState.LOADED
        target = next(e.entity_id for e in entities if e.domain == "notify")
        await hass.services.async_call(
            "notify",
            "send_message",
            {"title": "TEST", "message": "Matrix test OK"},
            target={"entity_id": target},
            blocking=True,
        )
        assert (
            calls[-1][0] == "/api/v1/message"
            and calls[-1][1]["message"] == "Matrix test OK"
        )
        switch = next(
            e.entity_id
            for e in entities
            if e.unique_id == "test_layout_switch_doorbell"
        )
        for action in ("turn_on", "turn_off"):
            await hass.services.async_call(
                "switch", action, {}, target={"entity_id": switch}, blocking=True
            )
        assert [path for path, _ in calls[-2:]] == [
            "/api/v1/layouts/show",
            "/api/v1/events/cancel",
        ]
        print("notify.send_message, switch.turn_on and switch.turn_off OK")
        await hass.services.async_call(
            "switch", "turn_on", {}, target={"entity_id": switch}, blocking=True
        )
        hass.states.async_set("sensor.matrix_test", "21.5")
        await hass.async_block_till_done()
        assert calls[-1] == (
            "/api/v1/events/sensors",
            {"id": "ha-layout:doorbell", "values": {"reading": "21.5"}},
        )
        hass.states.async_set("sensor.matrix_test", "unavailable")
        await hass.async_block_till_done()
        assert calls[-1] == (
            "/api/v1/events/sensors",
            {"id": "ha-layout:doorbell", "values": {}},
        )
        await hass.services.async_call(
            "switch", "turn_off", {}, target={"entity_id": switch}, blocking=True
        )
        count = len(calls)
        hass.states.async_set("sensor.matrix_test", "22.0")
        await hass.async_block_till_done()
        assert len(calls) == count

        # Exercise HA's actual reauthentication flow, including a rejected
        # credential and reload, without changing the existing entity IDs.
        original_data = dict(entry.data)
        original_ids = {item.entity_id for item in entities}
        locked = True
        coordinator = hass.data["smart_matrix_display"][entry.entry_id]["coordinator"]
        await coordinator.async_refresh()
        await hass.async_block_till_done()
        progress = hass.config_entries.flow.async_progress_by_handler("smart_matrix_display")
        flow = next(item for item in progress if item["context"].get("entry_id") == entry.entry_id)
        rejected = await hass.config_entries.flow.async_configure(flow["flow_id"], {"token": "wrong"})
        assert rejected["errors"] == {"base": "invalid_auth"}
        result = await hass.config_entries.flow.async_configure(flow["flow_id"], {"token": fixture_token})
        assert result["type"] == "abort" and result["reason"] == "reauth_successful"
        await hass.async_block_till_done()
        assert entry.state == config_entries.ConfigEntryState.LOADED
        assert dict(entry.data) == {**original_data, "token": fixture_token}
        assert {item.entity_id for item in er.async_entries_for_config_entry(er.async_get(hass), entry.entry_id)} == original_ids
        print("HA authentication failure, rejected token, reauthentication and unchanged entity IDs OK")
        count = len(calls)
        await hass.config_entries.async_unload(entry.entry_id)
        hass.states.async_set("sensor.matrix_test", "23.0")
        await hass.async_block_till_done()
        assert len(calls) == count
        print("Live sensor subscription, unavailable fallback and unload OK")
    finally:
        await hass.async_stop(force=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
        asyncio.run(run(pathlib.Path(folder)), loop_factory=asyncio.SelectorEventLoop)
