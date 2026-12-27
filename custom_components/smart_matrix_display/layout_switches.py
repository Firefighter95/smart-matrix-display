"""Pure layout discovery and defaults shared by coordinator and switch entities."""

from __future__ import annotations

import re
from typing import Any


def layout_switches(layouts: list[Any]) -> dict[str, dict[str, Any]]:
    """Expose saved notification layouts; explicit metadata always wins."""
    result = {}
    for layout in layouts:
        if not isinstance(layout, dict):
            continue
        layout_id = layout.get("id")
        if not isinstance(layout_id, str) or not layout_id or len(layout_id) > 64:
            continue
        metadata = layout.get("metadata")
        if not isinstance(metadata, dict):
            metadata = {}
        flag = metadata.get("haSwitch")
        elements = layout.get("elements", [])
        if not isinstance(elements, list):
            continue
        visible = [e for e in elements if isinstance(e, dict) and e.get("visible", True)]
        static = bool(visible) and all(
            e.get("type") not in {"dynamic_text", "clock", "date", "message_title", "message_body", "timer", "progress"}
            and "{{" not in str(e.get("text", ""))
            and (not isinstance(e.get("dataSource"), dict) or e["dataSource"].get("type") in (None, "static"))
            for e in visible
        )
        category = layout.get("category")
        expose = flag is True or (flag is not False and (
            category == "home_assistant" or (category in ("generic_message", "alert") and static)
        ))
        if not expose:
            continue
        bell = layout_id.lower() in ("doorbell", "deurbel")
        duration = metadata.get("haDuration", 15 if bell else 0)
        priority = metadata.get("haPriority", 60)
        if not isinstance(duration, int) or isinstance(duration, bool) or not 0 <= duration <= 86400:
            duration = 0
        if not isinstance(priority, int) or isinstance(priority, bool) or not 0 <= priority <= 100:
            priority = 60
        payload = metadata.get("haPayload", {})
        if not isinstance(payload, dict):
            payload = {}
        # Only read explicitly allowed sensors. Never trust a layout downloaded
        # from a LAN device to authorize access to arbitrary HA states.
        bindings = {}
        for element in visible:
            source = element.get("dataSource")
            if not isinstance(source, dict) or source.get("type") != "home_assistant":
                continue
            entity = source.get("entityId")
            key = element.get("id")
            if (isinstance(entity, str) and re.fullmatch(r"(?:binary_)?sensor\.[a-z0-9_]+", entity)
                    and isinstance(key, str) and re.fullmatch(r"[a-zA-Z0-9_-]{1,64}", key)):
                bindings[key] = entity
        result[layout_id] = {
            "bindings": bindings,
            "name": str(layout.get("name") or layout_id),
            "duration": duration,
            "priority": priority,
            "payload": {"title": "DEURBEL", "message": "BEZOEKER", **payload} if bell else payload,
        }
    return result

def resolve_payload(spec, get_state, allowed):
    """Snapshot permitted values on activation, without attributes or templates."""
    payload = dict(spec["payload"])
    values = {}
    for key, entity in spec.get("bindings", {}).items():
        if entity not in allowed:
            continue
        state = get_state(entity)
        if state and state.state not in ("unknown", "unavailable"):
            values[key] = state.state[:80]
    if spec.get("bindings"):
        payload["sensors"] = values
    return payload
