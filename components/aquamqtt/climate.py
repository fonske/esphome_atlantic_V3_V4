import esphome.codegen as cg
from esphome.components import climate
import esphome.config_validation as cv

from . import AQUAMQTT_CHILD_SCHEMA, CONF_AQUAMQTT_ID, aquamqtt_ns, require_mitm

DEPENDENCIES = ["aquamqtt"]

AquaClimate = aquamqtt_ns.class_("AquaClimate", climate.Climate)

CONFIG_SCHEMA = climate.climate_schema(AquaClimate, icon="mdi:water-boiler").extend(
    AQUAMQTT_CHILD_SCHEMA
)

FINAL_VALIDATE_SCHEMA = require_mitm("climate")


async def to_code(config):
    parent = await cg.get_variable(config[CONF_AQUAMQTT_ID])
    var = await climate.new_climate(config)
    await cg.register_parented(var, parent)
    cg.add(parent.add_listener(var))
