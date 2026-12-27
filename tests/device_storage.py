"""Check append, replacement and cleanup of a uniquely named test layout."""

import argparse
import copy
import json
import urllib.request
import uuid


def run(host, device_id):
    base = "http://" + host + "/api/v1/"

    def request(path, data=None, method=None):
        body = json.dumps(data).encode() if data is not None else None
        req = urllib.request.Request(
            base + path, body, {"Content-Type": "application/json"}, method=method
        )
        with urllib.request.urlopen(req, timeout=10) as response:
            return json.load(response)

    status = request("status")
    assert status["device_id"] == device_id and status["online"]
    assert status["mode"] == "CLOCK" and not status["active_event_ids"]
    original = request("config")
    layout_id = "storage-test-" + uuid.uuid4().hex[:8]
    assert all(item["id"] != layout_id for item in original["layouts"])
    layout = {
        "schemaVersion": 1,
        "id": layout_id,
        "name": "Storage test",
        "category": "system",
        "width": 128,
        "height": 64,
        "metadata": {"haSwitch": False},
        "elements": [
            {
                "id": "label",
                "type": "text",
                "text": "TEST",
                "x": 4,
                "y": 4,
                "width": 120,
                "height": 8,
                "zIndex": 0,
                "visible": True,
            }
        ],
    }
    try:
        request("layouts/" + layout_id, layout, "PUT")
        expected = copy.deepcopy(original)
        expected["layouts"].append(layout)
        assert request("config") == expected
        layout["elements"][0]["text"] = "EDITED TEST"
        request("layouts/" + layout_id, layout, "PUT")
        assert request("config") == expected
        print("NVS append and replacement verified")
    except Exception:
        diagnostics = request("diagnostics")
        print(
            {
                key: diagnostics.get(key)
                for key in (
                    "storageError",
                    "nvsFreeEntries",
                    "nvsUsedEntries",
                    "heapFree",
                    "largestHeapBlock",
                )
            }
        )
        raise
    finally:
        request("layouts/" + layout_id, method="DELETE")
        assert request("config") == original
        print("Only the temporary layout was removed, original configuration verified")
    after = request("status")
    assert (
        after["mode"] == "CLOCK" and after["active_layout"] == status["active_layout"]
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", required=True)
    parser.add_argument("--device-id", required=True)
    args = parser.parse_args()
    run(args.host, args.device_id)
