#pragma once

#include <optional>

#include "dhw_state.h"

namespace esphome {
namespace aquamqtt {

enum OverrideMode : uint8_t {
  AM_MODE_STANDARD = 0,
  AM_MODE_PV_HP_ONLY = 1,
  AM_MODE_PV_HE_ONLY = 2,
  AM_MODE_PV_FULL = 3,
};

const char *override_mode_str(OverrideMode mode);

struct ActiveOverrides {
  bool operation_mode;
  bool operation_type;
  bool water_temp_target;
  bool heating_element_enabled;
  bool emergency_mode_enabled;
  bool installation_mode;
  bool exhaust_fan_mode;
  bool airduct_config;
};

/// Combination of AquaMQTT's HMIStateProxy and MainStateProxy:
/// reads frames from DHWState and, in MITM mode, applies the user overrides (194) and the
/// PV/solar indicator overrides (193) before the frames are forwarded or published.
class StateProxy {
 public:
  explicit StateProxy(DHWState *state) : state_(state), mutex_(xSemaphoreCreateMutex()) {}

  void set_mitm(bool mitm) { this->mitm_ = mitm; }
  void set_max_water_temperature(float t) { this->max_water_temp_ = t; }
  void set_absence_water_temperature(float t) { this->absence_water_temp_ = t; }
  void set_override_time(bool b) { this->override_time_ = b; }
  float get_max_water_temperature() const { return this->max_water_temp_; }
  float get_absence_water_temperature() const { return this->absence_water_temp_; }
  bool is_mitm() const { return this->mitm_; }
  bool is_override_time() const { return this->override_time_; }

  size_t copy_frame(uint8_t frame_id, uint8_t *buffer, msg::ProtocolVersion &version, msg::ProtocolChecksum &type);

  // --- override setters (std::nullopt clears the override) ---
  void set_operation_mode(std::optional<msg::HMIOperationMode> v);
  void set_operation_type(std::optional<msg::HMIOperationType> v);
  void set_installation_mode(std::optional<msg::HMIInstallation> v);
  void set_water_temp_target(std::optional<float> v);
  void set_heating_element_enabled(std::optional<bool> v);
  void set_emergency_mode_enabled(std::optional<bool> v);
  void set_fan_exhaust_mode(std::optional<msg::HMIFanExhaust> v);
  void set_airduct_config(std::optional<msg::HMIAirDuctConfig> v);
  void set_pv_mode_heat_pump(bool enabled);
  void set_pv_mode_heat_element(bool enabled);
  void reset_overrides();

  void update_time(uint8_t seconds, uint8_t minutes, uint8_t hours, uint8_t day, uint8_t month, uint16_t year);

  bool is_pv_mode_heat_pump() const;
  bool is_pv_mode_heat_element() const;
  OverrideMode get_override_mode() const;
  ActiveOverrides get_active_overrides() const;

 protected:
  struct Lock {
    explicit Lock(SemaphoreHandle_t m) : m_(m) { xSemaphoreTake(m_, portMAX_DELAY); }
    ~Lock() { xSemaphoreGive(m_); }
    SemaphoreHandle_t m_;
  };

  OverrideMode current_override_mode_() const;
  void apply_hmi_overrides_(uint8_t *buffer, msg::ProtocolVersion version) const;
  void apply_main_overrides_(uint8_t *buffer, msg::ProtocolVersion version) const;
  void mark_dirty_(uint32_t bits) { this->state_->dirty.fetch_or(bits); }

  DHWState *state_;
  SemaphoreHandle_t mutex_;

  bool mitm_{true};
  float max_water_temp_{62.0f};
  float absence_water_temp_{20.0f};
  bool override_time_{true};

  bool time_set_{false};
  uint8_t t_sec_{0}, t_min_{0}, t_hour_{0}, t_day_{0}, t_month_{0};
  uint16_t t_year_{0};

  std::optional<float> target_temperature_;
  std::optional<msg::HMIOperationType> operation_type_;
  std::optional<msg::HMIOperationMode> operation_mode_;
  std::optional<msg::HMIInstallation> installation_mode_;
  std::optional<msg::HMIFanExhaust> fan_exhaust_mode_;
  std::optional<msg::HMIAirDuctConfig> airduct_config_;
  std::optional<bool> emergency_mode_enabled_;
  std::optional<bool> heating_element_enabled_;
  bool pv_heat_pump_{false};
  bool pv_heat_element_{false};
};

}  // namespace aquamqtt
}  // namespace esphome
