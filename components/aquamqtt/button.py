import esphome.codegen as cg
from esphome.components import button
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_CONFIG

from . import AQUAMQTT_CHILD_SCHEMA, CONF_AQUAMQTT_ID, aquamqtt_ns, require_mitm

DEPENDENCIES = ["aquamqtt"]

CONF_RESET_OVERRIDES = "reset_overrides"

AquaResetOverridesButton = aquamqtt_ns.class_("AquaResetOverridesButton", button.Button)

CONFIG_SCHEMA = AQUAMQTT_CHILD_SCHEMA.extend(
    {
        cv.Optional(CONF_RESET_OVERRIDES): button.button_schema(
            AquaResetOverridesButton,
            icon="mdi:restore",
            entity_category=ENTITY_CATEGORY_CONFIG,
        ),
    }
)

FINAL_VALIDATE_SCHEMA = require_mitm("button")


async def to_code(config):
    parent = await cg.get_variable(config[CONF_AQUAMQTT_ID])
    if conf := config.get(CONF_RESET_OVERRIDES):
        var = await button.new_button(conf)
        await cg.register_parented(var, parent)
