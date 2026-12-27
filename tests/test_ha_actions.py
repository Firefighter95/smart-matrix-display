"""Exercise the actual HA entities with a simulated coordinator and transport."""

import asyncio
import unittest
from types import SimpleNamespace
from unittest.mock import AsyncMock, Mock

try:
    from homeassistant.components.notify import NotifyEntityFeature

    from custom_components.smart_matrix_display import notify, switch
    from custom_components.smart_matrix_display.config_flow import _entry_data, _schema
    from custom_components.smart_matrix_display.const import DOMAIN
    from custom_components.smart_matrix_display.layout_switches import layout_switches
except ModuleNotFoundError as err:
    if err.name != "homeassistant":
        raise
    raise unittest.SkipTest("Home Assistant is not installed") from err


class EntityActions(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.api = AsyncMock()
        self.status = {
            "event_queue_version": 1,
            "layout_switches": layout_switches(
                [
                    {"id": "doorbell", "name": "Deurbel", "category": "home_assistant"},
                    {
                        "id": "door",
                        "name": "Door",
                        "metadata": {"haSwitch": True, "haPriority": 70},
                        "elements": [
                            {
                                "id": name,
                                "dataSource": {
                                    "type": "home_assistant",
                                    "entityId": "sensor." + name,
                                },
                            }
                            for name in ("allowed", "private")
                        ],
                    },
                ]
            ),
        }
        coordinator = SimpleNamespace(
            data=self.status,
            last_update_success=True,
            async_refresh=AsyncMock(),
            async_add_listener=Mock(),
        )
        entry = SimpleNamespace(
            entry_id="entry",
            data={"layout_sensors": ["sensor.allowed"]},
            async_on_unload=Mock(),
        )
        runtime = {
            "api": self.api,
            "device_id": "test",
            "coordinator": coordinator,
            "name": "Matrix",
        }
        self.hass = SimpleNamespace(
            data={DOMAIN: {"entry": runtime}},
            states=SimpleNamespace(get=Mock(return_value=SimpleNamespace(state="42"))),
        )
        entities = []
        await switch.async_setup_entry(self.hass, entry, entities.extend)
        await notify.async_setup_entry(self.hass, entry, entities.extend)
        self.power, self.bell, self.door, self.notify = entities
        for entity in entities:
            entity.hass = self.hass
        self.discover = coordinator.async_add_listener.call_args.args[0]
        self.entities = entities

    async def test_switches(self):
        self.assertEqual(self.bell.unique_id, "test_layout_switch_doorbell")
        self.assertEqual(self.bell.name, "Deurbel")
        await self.bell.async_turn_on()
        data = self.api.async_show_layout.call_args.args[0]
        self.assertEqual(
            (data["hold"], data["priority"], data["duration"]), (False, 60, 15)
        )
        await self.door.async_turn_on()
        data = self.api.async_show_layout.call_args.args[0]
        self.assertEqual((data["hold"], data["priority"]), (True, 70))
        self.assertEqual(data["payload"], {"sensors": {"allowed": "42"}})
        self.hass.states.get.assert_called_once_with("sensor.allowed")
        self.status.update(
            active_event_ids=["ha-layout:door"], active_event={"id": "alarm"}
        )
        self.assertTrue(self.door.is_on)
        self.assertTrue(self.door.extra_state_attributes["queued"])
        await self.door.async_turn_off()
        self.api.async_cancel_event.assert_awaited_once_with("ha-layout:door")
        self.api.async_clear_display.assert_not_awaited()
        self.status["active_event_ids"] = []
        self.assertFalse(self.door.is_on)

    async def test_discovery(self):
        self.discover()
        self.assertEqual(len(self.entities), 4)
        self.status["layout_switches"]["new"] = {"name": "New"}
        self.discover()
        self.assertEqual(len(self.entities), 5)
        del self.status["layout_switches"]["door"]
        self.assertFalse(self.door.available)
        self.status.pop("event_queue_version")
        self.assertFalse(self.bell.available)

    async def test_notification(self):
        self.assertEqual(self.notify.supported_features, NotifyEntityFeature.TITLE)
        await self.notify.async_send_message(message="Test", title="Title")
        data = self.api.async_send_message.call_args.args[0]
        self.assertEqual(
            (data["message"], data["title"], data["duration"], data["priority"]),
            ("Test", "Title", 20, 50),
        )

    async def test_sensor_config(self):
        data = _schema()({"host": "matrix.local", "layout_sensors": ["sensor.test"]})
        self.assertEqual(_entry_data(data)["layout_sensors"], ["sensor.test"])

    async def test_live_sensors_coalesce_and_update_a_queued_layout(self):
        self.hass.async_create_task = asyncio.create_task
        self.status.update(
            live_sensor_updates=True,
            active_event_ids=["ha-layout:door"],
            active_event={"id": "alarm"},
        )
        self.api.async_update_layout_sensors.return_value = {"updated": True}
        event = SimpleNamespace(data={"entity_id": "sensor.allowed"})
        self.door._sensor_changed(event)
        task = self.door._binding_task
        self.door._sensor_changed(event)
        self.assertIs(task, self.door._binding_task)
        await task
        self.api.async_update_layout_sensors.assert_awaited_once_with(
            "ha-layout:door", {"allowed": "42"}
        )
        self.api.async_show_layout.assert_not_called()
        self.assertTrue(self.door.extra_state_attributes["queued"])

    async def test_live_sensor_updates_clear_unavailable_values(self):
        self.hass.async_create_task = asyncio.create_task
        self.status.update(
            live_sensor_updates=True, active_event_ids=["ha-layout:door"]
        )
        self.hass.states.get.return_value = SimpleNamespace(state="unavailable")
        self.api.async_update_layout_sensors.return_value = {"updated": True}
        self.door._sensor_changed(SimpleNamespace(data={"entity_id": "sensor.allowed"}))
        await self.door._binding_task
        self.api.async_update_layout_sensors.assert_awaited_once_with(
            "ha-layout:door", {}
        )

    async def test_live_sensors_do_not_send_for_old_firmware_or_inactive_events(self):
        event = SimpleNamespace(data={"entity_id": "sensor.allowed"})
        self.status["active_event_ids"] = ["ha-layout:door"]
        self.door._sensor_changed(event)
        self.assertIsNone(self.door._binding_task)
        self.status.update(live_sensor_updates=True, active_event_ids=[])
        self.door._sensor_changed(event)
        self.assertIsNone(self.door._binding_task)
        self.status["active_event_ids"] = ["ha-layout:door"]
        self.door._sensor_changed(SimpleNamespace(data={"entity_id": "sensor.private"}))
        self.assertIsNone(self.door._binding_task)
