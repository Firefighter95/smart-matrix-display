"""Check production guards and optionally stage a key without enforcing it.

No WiFi reconnect, required-mode activation or real notification is performed.
Run only against the explicitly selected, idle display after a tested OTA.
"""

import argparse
import json
import pathlib
import re
import secrets
import urllib.error
import urllib.request


def run(host, device_id, admin_path, api_path, stage, firmware):
    base = f"http://{host}/api/v1"

    def request(path, method="GET", data=None, headers=None, expected=200):
        payload = json.dumps(data).encode() if data is not None else None
        req = urllib.request.Request(
            base + path, data=payload, method=method,
            headers={"Content-Type": "application/json", **(headers or {})},
        )
        try:
            response = urllib.request.urlopen(req, timeout=12)
        except urllib.error.HTTPError as error:
            response = error
        with response:
            body = response.read()
            assert response.status == expected, (path, response.status, expected)
            assert response.headers.get("Cache-Control") == "no-store"
            assert response.headers.get("X-Content-Type-Options") == "nosniff"
            return json.loads(body)

    before = request("/status")
    assert before["online"] and before["device_id"] == device_id
    assert before["firmware"] == firmware
    assert before["mode"] == "CLOCK" and not before["active_event_ids"]
    config = request("/config")
    initial = request("/security")
    assert initial["healthy"] and not initial["required"]
    assert initial["adminConfigured"] and initial["recoveryProtected"]
    admin = admin_path.read_text(encoding="ascii").strip()
    assert re.fullmatch("[a-f0-9]{64}", admin)

    request("/security", "PUT", {"required": "invalid"}, expected=403)
    request("/security", "PUT", {"required": "invalid"}, {"X-Smart-Matrix-Admin-Token": "0" * 64}, expected=403)
    foreign = {"Origin": "http://untrusted.invalid"}
    request("/config", "PUT", {}, foreign, expected=403)
    request("/wifi", "PUT", {}, foreign, expected=403)
    request("/status", headers=foreign, expected=403)
    request("/status", headers={"Host": "untrusted.invalid", "Origin": "http://untrusted.invalid"}, expected=403)
    request("/security", "PUT", {"required": False}, {**foreign, "X-Smart-Matrix-Admin-Token": admin}, expected=403)
    request("/ota/firmware", "POST", {}, {**foreign, "X-Smart-Matrix-Token": admin}, expected=403)
    assert request("/config") == config and request("/security") == initial
    print("Rejected administrator requests and foreign-origin requests leave configuration unchanged")

    if stage:
        if not api_path.exists():
            # Exclusive create, outside the repository. Never print credentials.
            with api_path.open("x", encoding="ascii") as output:
                output.write(secrets.token_hex(32) + "\n")
        token = api_path.read_text(encoding="ascii").strip()
        assert re.fullmatch("[a-f0-9]{64}", token) and token != admin
        info = request("/security", "PUT", {"required": False, "token": token}, {"X-Smart-Matrix-Admin-Token": admin})
        assert info["configured"] and not info["required"] and info["healthy"]
    else:
        token = api_path.read_text(encoding="ascii").strip()
        assert re.fullmatch("[a-f0-9]{64}", token)

    request("/security/verify", expected=401)
    request("/security/verify", headers={"X-Smart-Matrix-Token": "0" * 64}, expected=401)
    verified = request("/security/verify", headers={"X-Smart-Matrix-Token": token})
    assert verified["verified"]
    assert request("/config", headers={"X-Smart-Matrix-Token": token}) == config
    after = request("/status")  # The existing tokenless HA integration still works.
    assert after["mode"] == "CLOCK" and after["active_layout"] == before["active_layout"]
    assert request("/config") == config
    for path in ("/status", "/config", "/security", "/logs"):
        public = json.dumps(request(path))
        assert token not in public and admin not in public
    print("Staged credential verification, legacy access, secret redaction and unchanged display configuration passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", required=True)
    parser.add_argument("--device-id", required=True)
    parser.add_argument("--admin-key", type=pathlib.Path, required=True)
    parser.add_argument("--api-key", type=pathlib.Path, required=True)
    parser.add_argument("--stage-key", action="store_true")
    parser.add_argument("--firmware", default="1.6.5-dev+security")
    args = parser.parse_args()
    run(args.host, args.device_id, args.admin_key, args.api_key, args.stage_key, args.firmware)
