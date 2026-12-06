#pragma once

#include <array>
#include <string>

#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/components/uart/uart.h"

#ifdef USE_SENSOR
#include "esphome/components/sensor/sensor.h"
#endif
#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif
#ifdef USE_TEXT_SENSOR
#include "esphome/components/text_sensor/text_sensor.h"
#endif
#ifdef USE_TIME
#include "esphome/components/time/real_time_clock.h"
#endif

#include "bus_tasks.h"
#include "dhw_state.h"
#include "state_proxy.h"

namespace esphome {
namespace aquamqtt {

// Keep these enums in sync with the key lists in sensor.py / binary_sensor.py / text_sensor.py.
enum SensorId : uint8_t {
  // main controller (193)
  S_WATER_TEMPERATURE,
  S_WATER_TEMPERATURE_LOWER,
  S_WATER_TEMPERATURE_UPPER,
  S_SUPPLY_AIR_TEMPERATURE,
  S_EVAPORATOR_UPPER_AIR_TEMPERATURE,
  S_EVAPORATOR_LOWER_AIR_TEMPERATURE,
  S_COMPRESSOR_OUTLET_TEMPERATURE,
  S_FAN_PWM,
  S_ERROR_CODE,
  S_SETTING_FAN_PWM_1,
  S_SETTING_FAN_PWM_2,
  S_SETTING_FAN_PWM_3,
  S_SETTING_MIN_TARGET_TEMPERATURE,
  S_SETTING_LEGIONELLA_TEMPERATURE,
  S_SETTING_HEAT_ELEMENT_WATTAGE,
  S_SETTING_BOILER_CAPACITY,
  // hmi (194)
  S_WATER_TEMPERATURE_TARGET,
  S_ANTI_LEGIONELLA_PER_MONTH,
  // energy (67) / extra (217)
  S_TOTAL_HEAT_PUMP_HOURS,
  S_TOTAL_HEATING_ELEMENT_HOURS,
  S_TOTAL_HOURS,
  S_TOTAL_ENERGY,
  S_POWER_HEAT_PUMP,
  S_POWER_HEATING_ELEMENT,
  S_POWER_TOTAL,
  S_TOTAL_WATER_PRODUCTION,
  S_VOLTAGE_GRID,
  S_AMPERAGE,
  S_DIAG_AIR_TEMP_MAX,
  S_DIAG_AIR_TEMP_MIN,
  S_DIAG_EVA_UPPER_TEMP_MAX,
  S_DIAG_EVA_UPPER_TEMP_MIN,
  S_DIAG_EVA_LOWER_TEMP_MAX,
  S_DIAG_EVA_LOWER_TEMP_MIN,
  S_DIAG_COMPRESSOR_TEMP_MAX,
  S_DIAG_COMPRESSOR_TEMP_MIN,
  S_DIAG_WATER_TEMP_MAX,
  S_DIAG_WATER_TEMP_MIN,
  // serial statistics, per channel (listener, main, hmi) x (handled, unhandled, crc, dropped, sent)
  S_STATS_FIRST,
  S_STATS_LAST = S_STATS_FIRST + 15 - 1,
  S_COUNT
};

enum BinarySensorId : uint8_t {
  B_STATE_HEAT_PUMP,
  B_STATE_HEATING_ELEMENT,
  B_STATE_EXT_BOILER,
  B_STATE_FAN,
  B_STATE_DEFROST,
  B_STATE_PV,
  B_STATE_SOLAR,
  B_CAPABILITY_HEAT_EXCHANGER,
  B_CAPABILITY_CIRCULATION,
  B_CAPABILITY_PV_INPUT,
  B_CAPABILITY_COMMUNICATION,
  B_CAPABILITY_ANTI_DRY_HEATING,
  B_EMERGENCY_MODE,
  B_HEATING_ELEMENT_ENABLED,
  B_PV_INPUT_ACTIVATED,
  B_COUNT
};

enum TextSensorId : uint8_t {
  T_OPERATION_MODE,
  T_OPERATION_TYPE,
  T_TIME,
  T_DATE,
  T_TIMER_WINDOW_A,
  T_TIMER_WINDOW_B,
  T_AIRDUCT_CONFIG,
  T_FAN_EXHAUST_CONFIG,
  T_INSTALLATION_CONFIG,
  T_TEST_MODE,
  T_SETUP_STATE,
  T_HMI_VERSION,
  T_MAIN_VERSION,
  T_BOILER_BRAND,
  T_PROTOCOL_VERSION,
  T_AQUAMQTT_MODE,
  T_OVERRIDE_MODE,
  T_ACTIVE_OVERRIDES,
  T_LAST_ERROR,
  T_COUNT
};

/// Values the control entities (select / number / switch / climate) mirror from the effective HMI frame.
struct HmiSnapshot {
  bool valid{false};
  float water_temp_target{NAN};
  int operation_mode{-1};
  int operation_type{-1};
  int installation{-1};
  int fan_exhaust{-1};
  int airduct{-1};
  int heating_element_enabled{-1};
  int emergency_mode{-1};
};

class AquaMQTTComponent;

/// Implemented by control entities so they can follow the effective HMI state.
class AquaListener {
 public:
  virtual ~AquaListener() = default;
  virtual void on_hmi_update(const HmiSnapshot &hmi) {}
  virtual void on_main_update(float water_temperature, bool heating) {}
};

class AquaMQTTComponent : public PollingComponent {
 public:
  void setup() override;
  void loop() override;
  void update() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  // configuration
  void set_listener_uart(uart::UARTComponent *u) { this->listener_uart_ = u; }
  void set_hmi_uart(uart::UARTComponent *u) { this->hmi_uart_ = u; }
  void set_main_uart(uart::UARTComponent *u) { this->main_uart_ = u; }
  void set_hmi_tx_enable_pin(GPIOPin *p) { this->hmi_tx_enable_ = p; }
  void set_main_tx_enable_pin(GPIOPin *p) { this->main_tx_enable_ = p; }
  void set_max_water_temperature(float t) { this->proxy_.set_max_water_temperature(t); }
  void set_absence_water_temperature(float t) { this->proxy_.set_absence_water_temperature(t); }
  void set_override_time(bool b) { this->proxy_.set_override_time(b); }
  void set_task_priority(uint8_t p) { this->task_priority_ = p; }
#ifdef USE_TIME
  void set_time(time::RealTimeClock *t) { this->time_ = t; }
#endif

#ifdef USE_SENSOR
  void set_sensor(uint8_t id, sensor::Sensor *s) { this->sensors_[id] = s; }
#endif
#ifdef USE_BINARY_SENSOR
  void set_binary_sensor(uint8_t id, binary_sensor::BinarySensor *s) { this->binary_sensors_[id] = s; }
#endif
#ifdef USE_TEXT_SENSOR
  void set_text_sensor(uint8_t id, text_sensor::TextSensor *s) { this->text_sensors_[id] = s; }
#endif

  void add_listener(AquaListener *l) { this->listeners_.push_back(l); }

  bool is_mitm() const { return this->listener_uart_ == nullptr; }
  StateProxy *proxy() { return &this->proxy_; }
  const HmiSnapshot &hmi() const { return this->hmi_; }

  /// Force re-reading / re-publishing of all frames (e.g. after an override change).
  void request_refresh(uint32_t bits = DIRTY_ALL) { this->state_.dirty.fetch_or(bits); }

 protected:
  void process_hmi_();
  void process_main_();
  void process_energy_();
  void process_extra_();
  void process_error_();
  void publish_stats_();
  void publish_overrides_();

  void pub_sensor_(uint8_t id, float value);
  void pub_binary_(uint8_t id, bool value);
  void pub_text_(uint8_t id, const std::string &value);

  DHWState state_;
  StateProxy proxy_{&state_};

  uart::UARTComponent *listener_uart_{nullptr};
  uart::UARTComponent *hmi_uart_{nullptr};
  uart::UARTComponent *main_uart_{nullptr};
  GPIOPin *hmi_tx_enable_{nullptr};
  GPIOPin *main_tx_enable_{nullptr};
  uint8_t task_priority_{4};

  ListenerTask *listener_task_{nullptr};
  HMITask *hmi_task_{nullptr};
  ControllerTask *controller_task_{nullptr};

#ifdef USE_TIME
  time::RealTimeClock *time_{nullptr};
#endif
  uint32_t last_time_update_{0};

#ifdef USE_SENSOR
  std::array<sensor::Sensor *, S_COUNT> sensors_{};
#endif
#ifdef USE_BINARY_SENSOR
  std::array<binary_sensor::BinarySensor *, B_COUNT> binary_sensors_{};
#endif
#ifdef USE_TEXT_SENSOR
  std::array<text_sensor::TextSensor *, T_COUNT> text_sensors_{};
#endif

  std::vector<AquaListener *> listeners_;
  HmiSnapshot hmi_;
  uint8_t last_error_request_id_{0};

  uint8_t buf_[msg::HEATPUMP_MAX_FRAME_LENGTH]{};
};

}  // namespace aquamqtt
}  // namespace esphome
