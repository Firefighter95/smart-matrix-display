"""Exercise live HA sensor bindings on a display with a temporary test layout."""

import argparse
import asyncio
import copy
import shutil
import sys
import tempfile
import time
import uuid
from pathlib import Path
from types import MappingProxyType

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
        from custom_components.smart_matrix_display.api import SmartMatrixApiClient

        async with ClientSession() as session:
            client = SmartMatrixApiClient(session, host, 80)
            before = await client.async_get_status()
            original = await client.async_get_config()
            assert (
                before["online"]
                and before["device_id"] == device_id
                and before.get("live_sensor_updates")
            )
            assert before["mode"] == "CLOCK" and not before["active_event_ids"]
            layout_id = "integration-sensor-test"
            event_id = "ha-layout:" + layout_id
            alarm_id = "sensor-test-" + uuid.uuid4().hex[:8]
            assert all(item["id"] != layout_id for item in original["layouts"])
            layout = {
                "schemaVersion": 1,
                "id": layout_id,
                "name": "Sensor test",
                "width": 128,
                "height": 64,
                "category": "home_assistant",
                "metadata": {"haSwitch": True, "haDuration": 4, "haPriority": 20},
                "elements": [
                    {
                        "id": "title",
                        "type": "text",
                        "text": "SENSORTEST",
                        "x": 4,
                        "y": 9,
                        "width": 120,
                        "height": 8,
                        "zIndex": 0,
                        "visible": True,
                        "color": "#70D7F4",
                    },
                    {
                        "id": "reading",
                        "type": "dynamic_text",
                        "x": 4,
                        "y": 28,
                        "width": 120,
                        "height": 16,
                        "zIndex": 1,
                        "visible": True,
                        "scale": 2,
                        "color": "#F4F7FF",
                        "dataSource": {
                            "type": "home_assistant",
                            "entityId": "sensor.matrix_test",
                            "path": "sensors.reading",
                            "fallback": "--",
                        },
                    },
                ],
            }
            created = False
            try:
                created = True
                await client._request("PUT", "/api/v1/layouts/" + layout_id, layout)
                expected = copy.deepcopy(original)
                expected["layouts"].append(layout)
                assert await client.async_get_config() == expected
                hass.states.async_set("sensor.matrix_test", "20.0")
                entry = config_entries.ConfigEntry(
                    data={
                        "host": host,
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
                    title="Sensor Test Matrix",
                    unique_id=device_id,
                )
                await hass.config_entries.async_add(entry)
                await hass.async_block_till_done()
                assert entry.state == config_entries.ConfigEntryState.LOADED
                registry = er.async_entries_for_config_entry(
                    er.async_get(hass), entry.entry_id
                )
                switch = next(
                    item.entity_id
                    for item in registry
                    if item.unique_id == device_id + "_layout_switch_" + layout_id
                )
                coordinator = hass.data["smart_matrix_display"][entry.entry_id][
                    "coordinator"
                ]

                async def turn(action):
                    await hass.services.async_call(
                        "switch",
                        action,
                        {},
                        target={"entity_id": switch},
                        blocking=True,
                    )

                started = time.monotonic()
                await turn("turn_on")
                initial = (await client.async_get_status())["active_event"]
                assert (
                    initial["id"] == event_id
                    and initial["priority"] == 20
                    and initial["duration"] == 4
                )
                hass.states.async_set("sensor.matrix_test", "21.5")
                await hass.async_block_till_done()
                updated = (await client.async_get_status())["active_event"]
                assert updated["id"] == event_id and updated["sensorRevision"] == 1
                assert updated["duration"] == 4 and updated["priority"] == 20
                hass.states.async_set("sensor.matrix_test", "unavailable")
                await hass.async_block_till_done()
                assert (await client.async_get_status())["active_event"][
                    "sensorRevision"
                ] == 2
                await asyncio.sleep(max(0, 5 - (time.monotonic() - started)))
                assert (
                    event_id
                    not in (await client.async_get_status())["active_event_ids"]
                )
                assert not (
                    await client.async_update_layout_sensors(
                        event_id, {"reading": "late"}
                    )
                )["updated"]
                await coordinator.async_refresh()
                assert hass.states.get(switch).state == "off"
                print(
                    "Live changes, unavailable fallback, unchanged duration and automatic off passed"
                )

                layout["metadata"]["haDuration"] = 0
                await client._request("PUT", "/api/v1/layouts/" + layout_id, layout)
                await coordinator.async_refresh()
                await turn("turn_on")
                await client.async_send_event(
                    {
                        "id": alarm_id,
                        "source": "portal",
                        "type": "test",
                        "priority": 21,
                        "duration": 2,
                        "payload": {"title": "TEST", "message": "WACHTRIJTEST"},
                    }
                )
                await coordinator.async_refresh()
                hass.states.async_set("sensor.matrix_test", "23.0")
                await hass.async_block_till_done()
                pending = (await client.async_get_status())["event_queue"]
                assert (
                    next(item for item in pending if item["id"] == event_id)[
                        "sensorRevision"
                    ]
                    == 1
                )
                await asyncio.sleep(2)
                resumed = (await client.async_get_status())["active_event"]
                assert (
                    resumed["id"] == event_id
                    and resumed["sensorRevision"] == 1
                    and resumed["hold"]
                )
                await turn("turn_off")
                print("Queued sensor update, resume and manual off passed")
                await hass.config_entries.async_unload(entry.entry_id)
            finally:
                if created:
                    await client.async_cancel_event(event_id)
                    await client.async_cancel_event(alarm_id)
                    await client._request("DELETE", "/api/v1/layouts/" + layout_id)
                    assert await client.async_get_config() == original
                    print(
                        "Temporary layout removed and original configuration verified"
                    )
            status = await client.async_get_status()
            assert (
                status["online"]
                and status["mode"] == "CLOCK"
                and not status["active_event_ids"]
            )
            assert (
                status["active_layout"] == before["active_layout"]
                and status["time_synced"]
            )
            assert status["uptime"] >= before["uptime"]
            print(status["firmware"], status["mode"], status["active_layout"])
    finally:
        await hass.async_stop(force=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", required=True)
    parser.add_argument("--device-id", required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as temporary:
        asyncio.run(
            run(Path(temporary), args.host, args.device_id),
            loop_factory=asyncio.SelectorEventLoop,
        )
