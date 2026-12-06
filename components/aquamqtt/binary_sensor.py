import esphome.codegen as cg
from esphome.components import binary_sensor
import esphome.config_validation as cv
from esphome.const import (
    DEVICE_CLASS_HEAT,
    DEVICE_CLASS_RUNNING,
    ENTITY_CATEGORY_DIAGNOSTIC,
)

from . import AQUAMQTT_CHILD_SCHEMA, CONF_AQUAMQTT_ID


def _state(icon, device_class=DEVICE_CLASS_RUNNING):
    return binary_sensor.binary_sensor_schema(icon=icon, device_class=device_class)


def _cap(icon):
    return binary_sensor.binary_sensor_schema(
        icon=icon, entity_category=ENTITY_CATEGORY_DIAGNOSTIC
    )


BINARY_SENSORS = {
    # main controller (193)
    "heat_pump": ("B_STATE_HEAT_PUMP", _state("mdi:heat-pump-outline")),
    "heating_element": ("B_STATE_HEATING_ELEMENT", _state("mdi:heating-coil", DEVICE_CLASS_HEAT)),
    "ext_boiler": ("B_STATE_EXT_BOILER", _state("mdi:water-boiler", DEVICE_CLASS_HEAT)),
    "fan": ("B_STATE_FAN", _state("mdi:fan")),
    "defrost": ("B_STATE_DEFROST", _state("mdi:snowflake-melt")),
    "pv": ("B_STATE_PV", _state("mdi:solar-power-variant")),
    "solar": ("B_STATE_SOLAR", _state("mdi:solar-panel")),
    "capability_heat_exchanger": ("B_CAPABILITY_HEAT_EXCHANGER", _cap("mdi:heat-wave")),
    "capability_circulation": ("B_CAPABILITY_CIRCULATION", _cap("mdi:sync")),
    "capability_pv_input": ("B_CAPABILITY_PV_INPUT", _cap("mdi:solar-power")),
    "capability_communication": ("B_CAPABILITY_COMMUNICATION", _cap("mdi:lan")),
    "capability_anti_dry_heating": ("B_CAPABILITY_ANTI_DRY_HEATING", _cap("mdi:water-alert")),
    # hmi (194)
    "emergency_mode": (
        "B_EMERGENCY_MODE",
        binary_sensor.binary_sensor_schema(icon="mdi:alarm-light-outline"),
    ),
    "heating_element_enabled": (
        "B_HEATING_ELEMENT_ENABLED",
        binary_sensor.binary_sensor_schema(icon="mdi:heating-coil"),
    ),
    "pv_input_activated": (
        "B_PV_INPUT_ACTIVATED",
        binary_sensor.binary_sensor_schema(icon="mdi:solar-power"),
    ),
}

CONFIG_SCHEMA = AQUAMQTT_CHILD_SCHEMA.extend(
    {cv.Optional(key): schema for key, (_, schema) in BINARY_SENSORS.items()}
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_AQUAMQTT_ID])
    for key, (cpp_id, _) in BINARY_SENSORS.items():
        if key not in config:
            continue
        sens = await binary_sensor.new_binary_sensor(config[key])
        cg.add(parent.set_binary_sensor(cg.RawExpression(f"esphome::aquamqtt::{cpp_id}"), sens))
