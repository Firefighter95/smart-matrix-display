"""Contract tests for AsyncWebServer route selection."""
import pathlib
import re
import unittest


class RouteTests(unittest.TestCase):
    def test_event_subroutes_are_not_captured_by_parent(self):
        source = (pathlib.Path(__file__).parents[1] / "firmware/src/api_server.cpp").read_text(encoding="utf-8")
        # A plain URI matches nested paths too in ESPAsyncWebServer 3.12.
        routes = re.findall(r'server_\.on\(AsyncURIMatcher::exact\("([^"]+)"\), (HTTP_\w+)', source)
        for path in ("events", "events/cancel", "events/skip", "events/sensors"):
            self.assertIn(("/api/v1/" + path, "HTTP_POST"), routes)
        self.assertNotIn('server_.on("/api/v1/', source)
        self.assertEqual(len(routes), len(set(routes)))
