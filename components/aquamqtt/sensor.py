import esphome.codegen as cg
from esphome.components import sensor
import esphome.config_validation as cv
from esphome.const import (
    DEVICE_CLASS_CURRENT,
    DEVICE_CLASS_DURATION,
    DEVICE_CLASS_ENERGY,
    DEVICE_CLASS_POWER,
    DEVICE_CLASS_TEMPERATURE,
    DEVICE_CLASS_VOLTAGE,
    DEVICE_CLASS_VOLUME,
    DEVICE_CLASS_WATER,
    ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_MEASUREMENT,
    STATE_CLASS_TOTAL_INCREASING,
    UNIT_AMPERE,
    UNIT_CELSIUS,
    UNIT_HOUR,
    UNIT_PERCENT,
    UNIT_VOLT,
    UNIT_WATT,
    UNIT_WATT_HOURS,
)

from . import AQUAMQTT_CHILD_SCHEMA, CONF_AQUAMQTT_ID

UNIT_LITRE = "L"


def _temp(diag=False, accuracy=1):
    return sensor.sensor_schema(
        unit_of_measurement=UNIT_CELSIUS,
        accuracy_decimals=accuracy,
        device_class=DEVICE_CLASS_TEMPERATURE,
        state_class=STATE_CLASS_MEASUREMENT,
        entity_category=ENTITY_CATEGORY_DIAGNOSTIC if diag else cv.UNDEFINED,
    )


def _pct(diag=False):
    return sensor.sensor_schema(
        unit_of_measurement=UNIT_PERCENT,
        accuracy_decimals=0,
        icon="mdi:fan",
        state_class=STATE_CLASS_MEASUREMENT,
        entity_category=ENTITY_CATEGORY_DIAGNOSTIC if diag else cv.UNDEFINED,
    )


def _hours():
    return sensor.sensor_schema(
        unit_of_measurement=UNIT_HOUR,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_DURATION,
        state_class=STATE_CLASS_TOTAL_INCREASING,
    )


def _power():
    return sensor.sensor_schema(
        unit_of_measurement=UNIT_WATT,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_POWER,
        state_class=STATE_CLASS_MEASUREMENT,
    )


def _counter():
    return sensor.sensor_schema(
        accuracy_decimals=0,
        icon="mdi:counter",
        state_class=STATE_CLASS_TOTAL_INCREASING,
        entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
    )


# key -> (C++ SensorId, schema); order is irrelevant, ids must match aquamqtt.h
SENSORS = {
    # --- main controller (193) ---
    "water_temperature": ("S_WATER_TEMPERATURE", _temp()),
    "water_temperature_lower": ("S_WATER_TEMPERATURE_LOWER", _temp()),
    "water_temperature_upper": ("S_WATER_TEMPERATURE_UPPER", _temp()),
    "supply_air_temperature": ("S_SUPPLY_AIR_TEMPERATURE", _temp()),
    "evaporator_upper_air_temperature": ("S_EVAPORATOR_UPPER_AIR_TEMPERATURE", _temp()),
    "evaporator_lower_air_temperature": ("S_EVAPORATOR_LOWER_AIR_TEMPERATURE", _temp()),
    "compressor_outlet_temperature": ("S_COMPRESSOR_OUTLET_TEMPERATURE", _temp()),
    "fan_pwm": ("S_FAN_PWM", _pct()),
    "error_code": (
        "S_ERROR_CODE",
        sensor.sensor_schema(accuracy_decimals=0, icon="mdi:alert-circle-outline"),
    ),
    "setting_fan_pwm_1": ("S_SETTING_FAN_PWM_1", _pct(diag=True)),
    "setting_fan_pwm_2": ("S_SETTING_FAN_PWM_2", _pct(diag=True)),
    "setting_fan_pwm_3": ("S_SETTING_FAN_PWM_3", _pct(diag=True)),
    "setting_min_target_temperature": (
        "S_SETTING_MIN_TARGET_TEMPERATURE",
        _temp(diag=True, accuracy=0),
    ),
    "setting_legionella_temperature": (
        "S_SETTING_LEGIONELLA_TEMPERATURE",
        _temp(diag=True, accuracy=0),
    ),
    "setting_heat_element_wattage": (
        "S_SETTING_HEAT_ELEMENT_WATTAGE",
        sensor.sensor_schema(
            unit_of_measurement=UNIT_WATT,
            accuracy_decimals=0,
            device_class=DEVICE_CLASS_POWER,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
    ),
    "setting_boiler_capacity": (
        "S_SETTING_BOILER_CAPACITY",
        sensor.sensor_schema(
            unit_of_measurement=UNIT_LITRE,
            accuracy_decimals=0,
            device_class=DEVICE_CLASS_VOLUME,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
    ),
    # --- hmi (194) ---
    "water_temperature_target": ("S_WATER_TEMPERATURE_TARGET", _temp(accuracy=1)),
    "anti_legionella_per_month": (
        "S_ANTI_LEGIONELLA_PER_MONTH",
        sensor.sensor_schema(
            accuracy_decimals=0,
            icon="mdi:bacteria-outline",
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
    ),
    # --- energy (67) / extra (217) ---
    "total_heat_pump_hours": ("S_TOTAL_HEAT_PUMP_HOURS", _hours()),
    "total_heating_element_hours": ("S_TOTAL_HEATING_ELEMENT_HOURS", _hours()),
    "total_hours": ("S_TOTAL_HOURS", _hours()),
    "total_energy": (
        "S_TOTAL_ENERGY",
        sensor.sensor_schema(
            unit_of_measurement=UNIT_WATT_HOURS,
            accuracy_decimals=0,
            device_class=DEVICE_CLASS_ENERGY,
            state_class=STATE_CLASS_TOTAL_INCREASING,
        ),
    ),
    "power_heat_pump": ("S_POWER_HEAT_PUMP", _power()),
    "power_heating_element": ("S_POWER_HEATING_ELEMENT", _power()),
    "power_total": ("S_POWER_TOTAL", _power()),
    "total_water_production": (
        "S_TOTAL_WATER_PRODUCTION",
        sensor.sensor_schema(
            unit_of_measurement=UNIT_LITRE,
            accuracy_decimals=0,
            device_class=DEVICE_CLASS_WATER,
            state_class=STATE_CLASS_TOTAL_INCREASING,
        ),
    ),
    "voltage_grid": (
        "S_VOLTAGE_GRID",
        sensor.sensor_schema(
            unit_of_measurement=UNIT_VOLT,
            accuracy_decimals=0,
            device_class=DEVICE_CLASS_VOLTAGE,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
    ),
    "amperage": (
        "S_AMPERAGE",
        sensor.sensor_schema(
            unit_of_measurement=UNIT_AMPERE,
            accuracy_decimals=2,
            device_class=DEVICE_CLASS_CURRENT,
            state_class=STATE_CLASS_MEASUREMENT,
        ),
    ),
    "diag_air_temperature_max": ("S_DIAG_AIR_TEMP_MAX", _temp(diag=True, accuracy=0)),
    "diag_air_temperature_min": ("S_DIAG_AIR_TEMP_MIN", _temp(diag=True, accuracy=0)),
    "diag_evaporator_upper_temperature_max": ("S_DIAG_EVA_UPPER_TEMP_MAX", _temp(diag=True, accuracy=0)),
    "diag_evaporator_upper_temperature_min": ("S_DIAG_EVA_UPPER_TEMP_MIN", _temp(diag=True, accuracy=0)),
    "diag_evaporator_lower_temperature_max": ("S_DIAG_EVA_LOWER_TEMP_MAX", _temp(diag=True, accuracy=0)),
    "diag_evaporator_lower_temperature_min": ("S_DIAG_EVA_LOWER_TEMP_MIN", _temp(diag=True, accuracy=0)),
    "diag_compressor_temperature_max": ("S_DIAG_COMPRESSOR_TEMP_MAX", _temp(diag=True, accuracy=0)),
    "diag_compressor_temperature_min": ("S_DIAG_COMPRESSOR_TEMP_MIN", _temp(diag=True, accuracy=0)),
    "diag_water_temperature_max": ("S_DIAG_WATER_TEMP_MAX", _temp(diag=True, accuracy=0)),
    "diag_water_temperature_min": ("S_DIAG_WATER_TEMP_MIN", _temp(diag=True, accuracy=0)),
}

# serial statistics: stats_<channel>_<metric>; index order must match AquaMQTTComponent::publish_stats_()
_CHANNELS = ["listener", "main", "hmi"]
_METRICS = ["msg_handled", "msg_unhandled", "msg_crc_fail", "dropped_bytes", "msg_sent"]
for _c, _ch in enumerate(_CHANNELS):
    for _v, _metric in enumerate(_METRICS):
        if _ch == "listener" and _metric == "msg_sent":
            continue
        SENSORS[f"stats_{_ch}_{_metric}"] = (_c * 5 + _v, _counter())

CONFIG_SCHEMA = AQUAMQTT_CHILD_SCHEMA.extend(
    {cv.Optional(key): schema for key, (_, schema) in SENSORS.items()}
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_AQUAMQTT_ID])
    for key, (cpp_id, _) in SENSORS.items():
        if key not in config:
            continue
        sens = await sensor.new_sensor(config[key])
        if isinstance(cpp_id, int):
            idx = cg.RawExpression(f"esphome::aquamqtt::S_STATS_FIRST + {cpp_id}")
        else:
            idx = cg.RawExpression(f"esphome::aquamqtt::{cpp_id}")
        cg.add(parent.set_sensor(idx, sens))
