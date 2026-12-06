"""AquaMQTT for ESPHome.

Port of https://github.com/tspopp/AquaMQTT (Atlantic / Thermor / Sauter / Austria Email / Windhager ...
heat pump water heaters with the Atlantic one-wire serial protocol) to an ESPHome external component.
"""

import logging

import esphome.codegen as cg
from esphome.components import uart
import esphome.config_validation as cv
from esphome.const import (
    CONF_ID,
    CONF_MODE,
    CONF_TIME_ID,
    CONF_UART_ID,
    PLATFORM_ESP32,
    PLATFORM_HOST,
)
import esphome.final_validate as fv
from esphome import pins

_LOGGER = logging.getLogger(__name__)

CODEOWNERS = []
DEPENDENCIES = ["uart"]
MULTI_CONF = False

CONF_AQUAMQTT_ID = "aquamqtt_id"
CONF_HMI_UART_ID = "hmi_uart_id"
CONF_MAIN_UART_ID = "main_uart_id"
CONF_HMI_TX_ENABLE_PIN = "hmi_tx_enable_pin"
CONF_MAIN_TX_ENABLE_PIN = "main_tx_enable_pin"
CONF_MAX_WATER_TEMPERATURE = "max_water_temperature"
CONF_ABSENCE_WATER_TEMPERATURE = "absence_water_temperature"
CONF_OVERRIDE_TIME = "override_time"
CONF_TASK_PRIORITY = "task_priority"

MODE_LISTENER = "LISTENER"
MODE_MITM = "MITM"

aquamqtt_ns = cg.esphome_ns.namespace("aquamqtt")
AquaMQTTComponent = aquamqtt_ns.class_("AquaMQTTComponent", cg.PollingComponent)

time_ns = cg.esphome_ns.namespace("time")
RealTimeClock = time_ns.class_("RealTimeClock", cg.Component)


def _validate_mode(config):
    mode = config[CONF_MODE]
    if mode == MODE_LISTENER:
        if CONF_UART_ID not in config:
            raise cv.Invalid("LISTENER mode requires 'uart_id'")
        for key in (
            CONF_HMI_UART_ID,
            CONF_MAIN_UART_ID,
            CONF_HMI_TX_ENABLE_PIN,
            CONF_MAIN_TX_ENABLE_PIN,
        ):
            if key in config:
                raise cv.Invalid(f"'{key}' is only valid in MITM mode")
    else:
        if CONF_HMI_UART_ID not in config or CONF_MAIN_UART_ID not in config:
            raise cv.Invalid("MITM mode requires 'hmi_uart_id' and 'main_uart_id'")
        if CONF_UART_ID in config:
            raise cv.Invalid("'uart_id' is only valid in LISTENER mode")
        if config[CONF_HMI_UART_ID] == config[CONF_MAIN_UART_ID]:
            raise cv.Invalid("'hmi_uart_id' and 'main_uart_id' must be different UARTs")
    if config[CONF_ABSENCE_WATER_TEMPERATURE] >= config[CONF_MAX_WATER_TEMPERATURE]:
        raise cv.Invalid(
            "'absence_water_temperature' must be lower than 'max_water_temperature'"
        )
    return config


CONFIG_SCHEMA = cv.All(
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(AquaMQTTComponent),
            cv.Optional(CONF_MODE, default=MODE_MITM): cv.one_of(
                MODE_LISTENER, MODE_MITM, upper=True
            ),
            cv.Optional(CONF_UART_ID): cv.use_id(uart.UARTComponent),
            cv.Optional(CONF_HMI_UART_ID): cv.use_id(uart.UARTComponent),
            cv.Optional(CONF_MAIN_UART_ID): cv.use_id(uart.UARTComponent),
            cv.Optional(CONF_HMI_TX_ENABLE_PIN): pins.gpio_output_pin_schema,
            cv.Optional(CONF_MAIN_TX_ENABLE_PIN): pins.gpio_output_pin_schema,
            cv.Optional(CONF_TIME_ID): cv.use_id(RealTimeClock),
            cv.Optional(CONF_OVERRIDE_TIME, default=True): cv.boolean,
            cv.Optional(CONF_MAX_WATER_TEMPERATURE, default=62.0): cv.float_range(
                min=30, max=75
            ),
            cv.Optional(CONF_ABSENCE_WATER_TEMPERATURE, default=20.0): cv.float_range(
                min=5, max=60
            ),
            cv.Optional(CONF_TASK_PRIORITY, default=4): cv.int_range(min=1, max=20),
        }
    ).extend(cv.polling_component_schema("5s")),
    # host is supported for testing against a pseudo terminal
    cv.only_on([PLATFORM_ESP32, PLATFORM_HOST]),
    _validate_mode,
)


def _final_validate(config):
    full = fv.full_config.get()
    for key in (CONF_UART_ID, CONF_HMI_UART_ID, CONF_MAIN_UART_ID):
        if key not in config:
            continue
        path = full.get_path_for_id(config[key])[:-1]
        uconf = full.get_config_for_path(path)
        baud = uconf.get("baud_rate")
        if baud is not None and not 9400 <= baud <= 9700:
            _LOGGER.warning(
                "aquamqtt: %s baud_rate is %s, the heat pump bus runs at ~9550 baud",
                key,
                baud,
            )
        if (
            config[CONF_MODE] == MODE_MITM
            and "port" not in uconf  # host platform test setup
            and ("tx_pin" not in uconf or "rx_pin" not in uconf)
        ):
            raise cv.Invalid(f"aquamqtt: UART '{key}' needs both tx_pin and rx_pin in MITM mode")
    return config


FINAL_VALIDATE_SCHEMA = _final_validate


def require_mitm(platform: str):
    """Final-validate helper for control platforms: they only work in MITM mode."""

    def validator(config):
        full = fv.full_config.get()
        path = full.get_path_for_id(config[CONF_AQUAMQTT_ID])[:-1]
        hub = full.get_config_for_path(path)
        if hub.get(CONF_MODE) != MODE_MITM:
            raise cv.Invalid(
                f"aquamqtt {platform} entities can only modify the heat pump in MITM mode"
            )
        return config

    return validator


AQUAMQTT_CHILD_SCHEMA = cv.Schema(
    {cv.GenerateID(CONF_AQUAMQTT_ID): cv.use_id(AquaMQTTComponent)}
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)

    if config[CONF_MODE] == MODE_LISTENER:
        u = await cg.get_variable(config[CONF_UART_ID])
        cg.add(var.set_listener_uart(u))
    else:
        cg.add(var.set_hmi_uart(await cg.get_variable(config[CONF_HMI_UART_ID])))
        cg.add(var.set_main_uart(await cg.get_variable(config[CONF_MAIN_UART_ID])))
        if CONF_HMI_TX_ENABLE_PIN in config:
            pin = await cg.gpio_pin_expression(config[CONF_HMI_TX_ENABLE_PIN])
            cg.add(var.set_hmi_tx_enable_pin(pin))
        if CONF_MAIN_TX_ENABLE_PIN in config:
            pin = await cg.gpio_pin_expression(config[CONF_MAIN_TX_ENABLE_PIN])
            cg.add(var.set_main_tx_enable_pin(pin))

    if CONF_TIME_ID in config:
        cg.add(var.set_time(await cg.get_variable(config[CONF_TIME_ID])))

    cg.add(var.set_override_time(config[CONF_OVERRIDE_TIME]))
    cg.add(var.set_max_water_temperature(config[CONF_MAX_WATER_TEMPERATURE]))
    cg.add(var.set_absence_water_temperature(config[CONF_ABSENCE_WATER_TEMPERATURE]))
    cg.add(var.set_task_priority(config[CONF_TASK_PRIORITY]))
