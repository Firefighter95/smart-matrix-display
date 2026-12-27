"""Exercise the Dutch Assist sentences and blueprint through HA Core."""

import asyncio
import tempfile
from pathlib import Path

from hassil import Intents, recognize
from homeassistant.components.automation.config import (
    AUTOMATION_BLUEPRINT_SCHEMA,
    PLATFORM_SCHEMA,
)
from homeassistant.components.blueprint.models import Blueprint, BlueprintInputs
from homeassistant.components.conversation.trigger import TRIGGER_SCHEMA
from homeassistant.core import HomeAssistant
from homeassistant.helpers import template
from homeassistant.util.yaml import load_yaml


async def run():
    with tempfile.TemporaryDirectory() as folder:
        hass = HomeAssistant(folder)
        template.async_setup(hass)
        path = Path("blueprints/automation/smart_matrix_display/assist.yaml")
        blueprint = Blueprint(
            load_yaml(str(path)),
            expected_domain="automation",
            schema=AUTOMATION_BLUEPRINT_SCHEMA,
        )
        assert not blueprint.validate()
        inputs = BlueprintInputs(
            blueprint, {"use_blueprint": {"input": {"display": "notify.test"}}}
        )
        inputs.validate()
        config = inputs.async_substitute()
        validated = PLATFORM_SCHEMA(config)
        trigger = TRIGGER_SCHEMA(config["triggers"][0])
        intents = Intents.from_dict(
            {
                "language": "nl",
                "intents": {"Matrix": {"data": [{"sentences": trigger["command"]}]}},
                "lists": {"bericht": {"wildcard": True}},
            }
        )
        for sentence in (
            "toon op de matrix de was is klaar",
            "zet op het scherm de was is klaar",
        ):
            result = recognize(sentence, intents)
            assert result and result.entities["bericht"].value == "de was is klaar"
        message = validated["actions"][0]["data"]["message"]
        assert (
            message.async_render({"trigger": {"slots": {"bericht": "Hallo matrix"}}})
            == "Hallo matrix"
        )
        assert not recognize("open de voordeur", intents)
        assert config["actions"][0]["target"]["entity_id"] == "notify.test"
        print("HA blueprint and Dutch Assist sentences OK")
        await hass.async_stop(force=True)


asyncio.run(run())
