import esphome.codegen as cg
from esphome.components import text_sensor
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_DIAGNOSTIC

from . import AQUAMQTT_CHILD_SCHEMA, CONF_AQUAMQTT_ID


def _ts(icon, diag=False):
    return text_sensor.text_sensor_schema(
        icon=icon, entity_category=ENTITY_CATEGORY_DIAGNOSTIC if diag else cv.UNDEFINED
    )


TEXT_SENSORS = {
    # hmi (194)
    "operation_mode": ("T_OPERATION_MODE", _ts("mdi:water-boiler-auto")),
    "operation_type": ("T_OPERATION_TYPE", _ts("mdi:clock-outline")),
    "time": ("T_TIME", _ts("mdi:clock-digital", diag=True)),
    "date": ("T_DATE", _ts("mdi:calendar", diag=True)),
    "timer_window_a": ("T_TIMER_WINDOW_A", _ts("mdi:timer-outline")),
    "timer_window_b": ("T_TIMER_WINDOW_B", _ts("mdi:timer-outline")),
    "airduct_config": ("T_AIRDUCT_CONFIG", _ts("mdi:air-filter", diag=True)),
    "fan_exhaust_config": ("T_FAN_EXHAUST_CONFIG", _ts("mdi:fan", diag=True)),
    "installation_config": ("T_INSTALLATION_CONFIG", _ts("mdi:cog", diag=True)),
    "test_mode": ("T_TEST_MODE", _ts("mdi:test-tube", diag=True)),
    "setup_state": ("T_SETUP_STATE", _ts("mdi:cog-outline", diag=True)),
    "hmi_version": ("T_HMI_VERSION", _ts("mdi:information-outline", diag=True)),
    # main (193)
    "main_version": ("T_MAIN_VERSION", _ts("mdi:information-outline", diag=True)),
    "boiler_brand": ("T_BOILER_BRAND", _ts("mdi:tag-outline", diag=True)),
    # aquamqtt state
    "protocol_version": ("T_PROTOCOL_VERSION", _ts("mdi:protocol", diag=True)),
    "aquamqtt_mode": ("T_AQUAMQTT_MODE", _ts("mdi:swap-horizontal", diag=True)),
    "override_mode": ("T_OVERRIDE_MODE", _ts("mdi:solar-power-variant")),
    "active_overrides": ("T_ACTIVE_OVERRIDES", _ts("mdi:pencil-lock", diag=True)),
    # error history (74)
    "last_error": ("T_LAST_ERROR", _ts("mdi:alert-outline", diag=True)),
}

CONFIG_SCHEMA = AQUAMQTT_CHILD_SCHEMA.extend(
    {cv.Optional(key): schema for key, (_, schema) in TEXT_SENSORS.items()}
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_AQUAMQTT_ID])
    for key, (cpp_id, _) in TEXT_SENSORS.items():
        if key not in config:
            continue
        sens = await text_sensor.new_text_sensor(config[key])
        cg.add(parent.set_text_sensor(cg.RawExpression(f"esphome::aquamqtt::{cpp_id}"), sens))
