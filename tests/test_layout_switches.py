import importlib.util
import pathlib
import unittest

path = pathlib.Path(__file__).parents[1] / "custom_components/smart_matrix_display/layout_switches.py"
spec = importlib.util.spec_from_file_location("layout_switches", path)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
discover = module.layout_switches


class LayoutSwitchTests(unittest.TestCase):
    def test_auto_and_explicit(self):
        layouts = [
            {"id": "doorbell", "name": "Doorbell", "category": "home_assistant", "elements": []},
            {"id": "door", "category": "alert", "elements": [{"type": "text", "text": "OPEN"}]},
            {"id": "p2000", "category": "p2000", "elements": [{"type": "text"}]},
            {"id": "dynamic", "category": "alert", "elements": [{"type": "dynamic_text"}]},
            {"id": "explicit", "category": "alert", "metadata": {"haSwitch": True, "haDuration": 5, "haPriority": 75}},
            {"id": "hidden", "category": "home_assistant", "metadata": {"haSwitch": False}},
        ]
        result = discover(layouts)
        self.assertEqual(set(result), {"doorbell", "door", "explicit"})
        self.assertEqual(result["doorbell"]["duration"], 15)
        self.assertEqual(result["door"]["duration"], 0)
        self.assertEqual(result["explicit"]["priority"], 75)
        self.assertEqual(result["explicit"]["duration"], 5)

    def test_invalid_values(self):
        spec = discover([{"id": "a", "category": "home_assistant", "metadata": {
            "haPriority": 200, "haDuration": -1, "haPayload": "invalid"
        }}])["a"]
        self.assertEqual(spec["priority"], 60)
        self.assertEqual(spec["duration"], 0)
        self.assertEqual(spec["payload"], {})


if __name__ == "__main__":
    unittest.main()
