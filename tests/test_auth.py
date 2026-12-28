"""Verify token handling and preserve existing entries during reauthentication."""

import unittest
from types import SimpleNamespace
from unittest.mock import AsyncMock, Mock, patch

from homeassistant.exceptions import ConfigEntryAuthFailed

from custom_components.smart_matrix_display.api import (
    SmartMatrixApiClient, SmartMatrixApiError, SmartMatrixAuthError,
)
from custom_components.smart_matrix_display.config_flow import SmartMatrixConfigFlow
from custom_components.smart_matrix_display.coordinator import SmartMatrixCoordinator


class Response:
    def __init__(self, status):
        self.status = status

    async def __aenter__(self):
        return self

    async def __aexit__(self, *args):
        pass

    async def json(self, **kwargs):
        return {"error": {"message": "denied"}} if self.status >= 400 else {"online": True}


class Authentication(unittest.IsolatedAsyncioTestCase):
    async def test_client_distinguishes_authentication_and_network_errors(self):
        session = SimpleNamespace(request=Mock(return_value=Response(401)))
        api = SmartMatrixApiClient(session, "matrix.local", 80, "private-fixture")
        with self.assertRaises(SmartMatrixAuthError) as raised:
            await api.async_get_status()
        self.assertNotIn("private-fixture", str(raised.exception))
        headers = session.request.call_args.kwargs["headers"]
        self.assertEqual(headers["X-Smart-Matrix-Token"], "private-fixture")
        session.request.return_value = Response(503)
        with self.assertRaises(SmartMatrixApiError) as raised:
            await api.async_get_status()
        self.assertNotIsInstance(raised.exception, SmartMatrixAuthError)

    async def test_coordinator_starts_reauth_for_required_and_optional_routes(self):
        for endpoint in ("async_get_status", "async_get_weather", "async_get_config", "async_get_audio_status"):
            api = AsyncMock()
            api.async_get_status.return_value = {"online": True}
            getattr(api, endpoint).side_effect = SmartMatrixAuthError("invalid credential")
            coordinator = SimpleNamespace(api=api, data={}, _last_full_poll=0)
            with self.assertRaises(ConfigEntryAuthFailed):
                await SmartMatrixCoordinator._async_update_data(coordinator)

    def flow(self):
        entry = SimpleNamespace(
            data={"host": "matrix.local", "port": 80, "token": "old", "layout_sensors": ["sensor.allowed"], "weather_entity": "weather.home", "future_setting": "preserve"},
            unique_id="device", entry_id="entry",
        )
        entries = SimpleNamespace(
            async_get_entry=Mock(return_value=entry), async_update_entry=Mock(), async_reload=AsyncMock(),
        )
        flow = SmartMatrixConfigFlow()
        flow.context = {"entry_id": "entry"}
        flow.hass = SimpleNamespace(config_entries=entries)
        flow.async_show_form = Mock(side_effect=lambda **kwargs: kwargs)
        flow.async_abort = Mock(side_effect=lambda **kwargs: kwargs)
        return flow, entry, entries

    async def test_reauth_preserves_all_other_settings_and_reloads_same_entry(self):
        flow, entry, entries = self.flow()
        with patch("custom_components.smart_matrix_display.config_flow._test_device", AsyncMock(return_value={"device_id": "device"})):
            result = await flow.async_step_reauth_confirm({"token": "new"})
        self.assertEqual(result["reason"], "reauth_successful")
        entries.async_update_entry.assert_called_once_with(entry, data={**entry.data, "token": "new"})
        entries.async_reload.assert_awaited_once_with("entry")

    async def test_rejected_token_and_wrong_device_do_not_modify_entry(self):
        for outcome in (SmartMatrixAuthError("denied"), {"device_id": "different"}):
            flow, entry, entries = self.flow()
            mock = AsyncMock(side_effect=outcome) if isinstance(outcome, Exception) else AsyncMock(return_value=outcome)
            with patch("custom_components.smart_matrix_display.config_flow._test_device", mock):
                result = await flow.async_step_reauth_confirm({"token": "new"})
            self.assertTrue(result.get("errors", {}).get("base") == "invalid_auth" or result.get("reason") == "wrong_device")
            entries.async_update_entry.assert_not_called()
            entries.async_reload.assert_not_awaited()

    async def test_reauth_accepts_legacy_host_identity_without_replacing_it(self):
        flow, entry, entries = self.flow()
        entry.unique_id = "host:matrix.local"
        with patch("custom_components.smart_matrix_display.config_flow._test_device", AsyncMock(return_value={"device_id": "E499FB01CC9C"})):
            result = await flow.async_step_reauth_confirm({"token": "new"})
        self.assertEqual(result["reason"], "reauth_successful")
        self.assertEqual(entry.unique_id, "host:matrix.local")
        self.assertEqual(entries.async_update_entry.call_args.kwargs["data"], {**entry.data, "token": "new"})
