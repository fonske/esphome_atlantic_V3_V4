import esphome.codegen as cg
from esphome.components import select
import esphome.config_validation as cv
from esphome.const import ENTITY_CATEGORY_CONFIG

from . import AQUAMQTT_CHILD_SCHEMA, CONF_AQUAMQTT_ID, aquamqtt_ns, require_mitm

DEPENDENCIES = ["aquamqtt"]

AquaSelect = aquamqtt_ns.class_("AquaSelect", select.Select)
SelectType = aquamqtt_ns.enum("SelectType", is_class=True)

# Option strings are the ones used by the original AquaMQTT MQTT API.
# The order MUST match the value tables in controls.cpp.
SELECT_TYPES = {
    "operation_mode": (
        SelectType.OPERATION_MODE,
        ["AUTO", "MAN ECO OFF", "MAN ECO ON", "BOOST", "ABSENCE"],
        "mdi:water-boiler-auto",
        cv.UNDEFINED,
    ),
    "operation_type": (
        SelectType.OPERATION_TYPE,
        ["ALWAYS ON", "TIME WINDOW", "OFF-PEAK HOURS"],
        "mdi:clock-outline",
        cv.UNDEFINED,
    ),
    "installation_config": (
        SelectType.INSTALLATION,
        [
            "HEAT PUMP ONLY",
            "BOILER BACKUP / HEAT PUMP PRIORITY",
            "BOILER BACKUP / HEAT PUMP OPTIMIZED",
            "BOILER BACKUP / BOILER OPTIMIZED",
            "BOILER BACKUP / BOILER PRIORITY",
            "HEAT PUMP AND SOLAR BACKUP",
        ],
        "mdi:cog",
        ENTITY_CATEGORY_CONFIG,
    ),
    "fan_exhaust_config": (
        SelectType.FAN_EXHAUST,
        ["STOP", "LOW SPEED", "HIGH SPEED"],
        "mdi:fan",
        ENTITY_CATEGORY_CONFIG,
    ),
    "airduct_config": (
        SelectType.AIRDUCT,
        ["INT/INT", "INT/EXT", "EXT/EXT"],
        "mdi:air-filter",
        ENTITY_CATEGORY_CONFIG,
    ),
}

CONFIG_SCHEMA = AQUAMQTT_CHILD_SCHEMA.extend(
    {
        cv.Optional(key): select.select_schema(
            AquaSelect, icon=icon, entity_category=cat
        )
        for key, (_, _, icon, cat) in SELECT_TYPES.items()
    }
)

FINAL_VALIDATE_SCHEMA = require_mitm("select")


async def to_code(config):
    parent = await cg.get_variable(config[CONF_AQUAMQTT_ID])
    for key, (sel_type, options, _, _) in SELECT_TYPES.items():
        if key not in config:
            continue
        var = await select.new_select(config[key], options=options)
        await cg.register_parented(var, parent)
        cg.add(var.set_type(sel_type))
        cg.add(parent.add_listener(var))
