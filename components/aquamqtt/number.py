import esphome.codegen as cg
from esphome.components import number
import esphome.config_validation as cv
from esphome.const import (
    CONF_MAX_VALUE,
    CONF_MIN_VALUE,
    CONF_MODE,
    CONF_STEP,
    DEVICE_CLASS_TEMPERATURE,
    UNIT_CELSIUS,
)

from . import AQUAMQTT_CHILD_SCHEMA, CONF_AQUAMQTT_ID, aquamqtt_ns, require_mitm

DEPENDENCIES = ["aquamqtt"]

CONF_WATER_TEMPERATURE_TARGET = "water_temperature_target"

AquaTargetTemperatureNumber = aquamqtt_ns.class_(
    "AquaTargetTemperatureNumber", number.Number
)

CONFIG_SCHEMA = AQUAMQTT_CHILD_SCHEMA.extend(
    {
        cv.Optional(CONF_WATER_TEMPERATURE_TARGET): number.number_schema(
            AquaTargetTemperatureNumber,
            unit_of_measurement=UNIT_CELSIUS,
            device_class=DEVICE_CLASS_TEMPERATURE,
            icon="mdi:thermometer-water",
        ).extend(
            {
                cv.Optional(CONF_MIN_VALUE, default=43.0): cv.float_,
                cv.Optional(CONF_MAX_VALUE, default=62.0): cv.float_,
                cv.Optional(CONF_STEP, default=1.0): cv.positive_float,
                cv.Optional(CONF_MODE, default="BOX"): cv.enum(
                    number.NUMBER_MODES, upper=True
                ),
            }
        ),
    }
)

FINAL_VALIDATE_SCHEMA = require_mitm("number")


async def to_code(config):
    parent = await cg.get_variable(config[CONF_AQUAMQTT_ID])
    if conf := config.get(CONF_WATER_TEMPERATURE_TARGET):
        var = await number.new_number(
            conf,
            min_value=conf[CONF_MIN_VALUE],
            max_value=conf[CONF_MAX_VALUE],
            step=conf[CONF_STEP],
        )
        await cg.register_parented(var, parent)
        cg.add(parent.add_listener(var))
