import esphome.codegen as cg
from esphome.components import switch
import esphome.config_validation as cv

from . import AQUAMQTT_CHILD_SCHEMA, CONF_AQUAMQTT_ID, aquamqtt_ns, require_mitm

DEPENDENCIES = ["aquamqtt"]

AquaSwitch = aquamqtt_ns.class_("AquaSwitch", switch.Switch, cg.Component)
SwitchType = aquamqtt_ns.enum("SwitchType", is_class=True)

# (type, icon, default restore mode)
# heating_element_enabled / emergency_mode mirror the effective HMI state and set an override when toggled.
# pv_mode_* are AquaMQTT's PV flags (flagPVModeHeatPump / flagPVModeHeatElement), restorable across reboots.
SWITCH_TYPES = {
    "heating_element_enabled": (SwitchType.HEATING_ELEMENT, "mdi:heating-coil", "DISABLED"),
    "emergency_mode": (SwitchType.EMERGENCY_MODE, "mdi:alarm-light-outline", "DISABLED"),
    "pv_mode_heat_pump": (SwitchType.PV_HEAT_PUMP, "mdi:solar-power-variant", "ALWAYS_OFF"),
    "pv_mode_heat_element": (SwitchType.PV_HEAT_ELEMENT, "mdi:solar-power-variant-outline", "ALWAYS_OFF"),
}

CONFIG_SCHEMA = AQUAMQTT_CHILD_SCHEMA.extend(
    {
        cv.Optional(key): switch.switch_schema(
            AquaSwitch, icon=icon, default_restore_mode=restore
        ).extend(cv.COMPONENT_SCHEMA)
        for key, (_, icon, restore) in SWITCH_TYPES.items()
    }
)

FINAL_VALIDATE_SCHEMA = require_mitm("switch")


async def to_code(config):
    parent = await cg.get_variable(config[CONF_AQUAMQTT_ID])
    for key, (sw_type, _, _) in SWITCH_TYPES.items():
        if key not in config:
            continue
        var = await switch.new_switch(config[key])
        await cg.register_component(var, config[key])
        await cg.register_parented(var, parent)
        cg.add(var.set_type(sw_type))
        cg.add(parent.add_listener(var))
