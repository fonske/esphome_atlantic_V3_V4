# AquaMQTT V3/V4 ESPHome external component

This is an ESPHome-native port of the AquaMQTT protocol implementation for the Atlantic Explorer V3 and V4 heat pumps.

## Current target

The component targets ESPHome 2026.9.x and ESP32/ESP-IDF. ESPHome's own UART component handles the physical UARTs; the AquaMQTT component only takes care of the V3/V4 framing and protocol handling.

Sensors, binary sensors, text sensors and the operation-mode select all use ESPHome's native entity platforms. The original custom MQTT client, Home Assistant MQTT discovery and custom Wi-Fi handling are not included.

## Repository layout

```
components/aquamqtt/
```

Put this directory in a Git repository and reference it with `external_components`.

## Hardware

Pin mapping on the AquaMQTT V2.0 board (Atom S3 Lite), as used in the example YAMLs:

| Signal  | GPIO   |
|---------|--------|
| MAIN RX | GPIO5  |
| MAIN TX | GPIO6  |
| HMI RX  | GPIO7  |
| HMI TX  | GPIO8  |
| DS18B20 | GPIO38 |

This board has no TX-enable pins, so `main_tx_enable_pin` and `hmi_tx_enable_pin` are not used.

Because ESPHome's public UART API does not expose the physical RX/TX GPIO numbers of a `UARTComponent`, the pins are specified twice: once in the native `uart:` blocks and once under `aquamqtt:`. Both must match.

### Listener or man-in-the-middle: PSTRH bridge

The `PSTRH` bridge (jumper) on the board must match the mode in your YAML:

| PSTRH | Mode | YAML |
|-------|------|------|
| Bridged | Listener (read only) | `aquamqtt-listener.yaml` |
| Open (bridge removed) | Man-in-the-middle (read and control) | `aquamqtt-mitm.yaml` |

## Wi-Fi provisioning

The example has no fixed Wi-Fi SSID or password. Instead, it starts an ESPHome fallback access point named `AquaMQTT V3/V4 Setup`. With `captive_portal:` enabled, connect to that hotspot and enter your real Wi-Fi credentials in the portal.

Change the hotspot and OTA passwords before installing the device.

## Using it from GitHub

Add this to your YAML:

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/fonske/esphome_atlantic_V3_V4
      ref: main
    components: [aquamqtt]
```

Then start from the supplied example YAML.

## Listener mode

The same protocol component can also run without MITM forwarding:

```yaml
aquamqtt:
  id: aquamqtt
  mode: listener
  uart_id: main_uart
```

In listener mode only one UART is used, and no frames are sent or modified.

## DS18B20 temperature sensor (optional)

The AquaMQTT V2.0 board (Atom S3 Lite) has a 3-pin connector for a DS18B20 temperature sensor, marked `ds18b20` on the board. Its pins are `GND`, `S` (data, connected to GPIO38) and `3V3`.

![AquaMQTT V2.0 board with the DS18B20 connector](images/ds18b20.jpg)

Both example YAMLs already contain the sensor, called `external_temp`:

```yaml
one_wire:
  - platform: gpio
    pin: GPIO38

sensor:
  - platform: dallas_temp
    id: external_temp
    name: external_temp
    update_interval: 30s
```

If you don't fit a DS18B20, remove the `one_wire:` block and the `dallas_temp` sensor from your YAML. With more than one DS18B20 on the wire, give each sensor an `address:`; ESPHome prints the addresses in the log at startup.

## Credits

Based on [AquaMQTT](https://github.com/tspopp/AquaMQTT) and the V5 port at [Heronimonimo/esphome_atlantic_v5](https://github.com/Heronimonimo/esphome_atlantic_v5).
