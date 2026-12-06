#include "controls.h"

#include <cmath>

#include "esphome/core/log.h"

namespace esphome {
namespace aquamqtt {

static const char *const TAG = "aquamqtt.control";

#ifdef USE_SELECT
// value tables, same order as the option lists in select.py
static const int OPERATION_MODES[] = {msg::OM_AUTO, msg::OM_ECO_INACTIVE, msg::OM_ECO_ACTIVE, msg::OM_BOOST,
                                      msg::OM_ABSENCE};
static const int OPERATION_TYPES[] = {msg::OT_ALWAYS_ON, msg::OT_TIMER, msg::OT_OFF_PEAK_HOURS};
static const int INSTALLATIONS[] = {msg::INST_HP_ONLY,           msg::INST_HP_AND_EXT_PRIO_HP,
                                    msg::INST_HP_AND_EXT_OPT_HP, msg::INST_HP_AND_EXT_OPT_EXT,
                                    msg::INST_HP_AND_EXT_PRIO_EXT, msg::INST_HP_AND_SOLAR};
static const int FAN_EXHAUSTS[] = {msg::EXHAUST_STOP, msg::EXHAUST_LOW_SPEED, msg::EXHAUST_HIGH_SPEED};
static const int AIRDUCTS[] = {msg::AD_INT_INT, msg::AD_INT_EXT, msg::AD_EXT_EXT};

static void select_table(SelectType t, const int *&table, size_t &n, int HmiSnapshot::*&field) {
  switch (t) {
    case SelectType::OPERATION_MODE:
      table = OPERATION_MODES, n = 5, field = &HmiSnapshot::operation_mode;
      break;
    case SelectType::OPERATION_TYPE:
      table = OPERATION_TYPES, n = 3, field = &HmiSnapshot::operation_type;
      break;
    case SelectType::INSTALLATION:
      table = INSTALLATIONS, n = 6, field = &HmiSnapshot::installation;
      break;
    case SelectType::FAN_EXHAUST:
      table = FAN_EXHAUSTS, n = 3, field = &HmiSnapshot::fan_exhaust;
      break;
    case SelectType::AIRDUCT:
    default:
      table = AIRDUCTS, n = 3, field = &HmiSnapshot::airduct;
      break;
  }
}

void AquaSelect::on_hmi_update(const HmiSnapshot &hmi) {
  const int *table;
  size_t n;
  int HmiSnapshot::*field;
  select_table(this->type_, table, n, field);
  const int value = hmi.*field;
  for (size_t i = 0; i < n; i++) {
    if (table[i] == value) {
      if (!this->has_state() || this->active_index() != i)
        this->publish_state(i);
      return;
    }
  }
}

void AquaSelect::control(size_t index) {
  const int *table;
  size_t n;
  int HmiSnapshot::*field;
  select_table(this->type_, table, n, field);
  if (index >= n)
    return;
  auto *p = this->parent_->proxy();
  const int v = table[index];
  switch (this->type_) {
    case SelectType::OPERATION_MODE:
      p->set_operation_mode(static_cast<msg::HMIOperationMode>(v));
      break;
    case SelectType::OPERATION_TYPE:
      p->set_operation_type(static_cast<msg::HMIOperationType>(v));
      break;
    case SelectType::INSTALLATION:
      p->set_installation_mode(static_cast<msg::HMIInstallation>(v));
      break;
    case SelectType::FAN_EXHAUST:
      p->set_fan_exhaust_mode(static_cast<msg::HMIFanExhaust>(v));
      break;
    case SelectType::AIRDUCT:
      p->set_airduct_config(static_cast<msg::HMIAirDuctConfig>(v));
      break;
  }
  ESP_LOGD(TAG, "Override '%s' -> index %u", this->get_name().c_str(), (unsigned) index);
  this->publish_state(index);
}
#endif

#ifdef USE_NUMBER
void AquaTargetTemperatureNumber::on_hmi_update(const HmiSnapshot &hmi) {
  if (std::isnan(hmi.water_temp_target))
    return;
  if (!this->has_state() || this->state != hmi.water_temp_target)
    this->publish_state(hmi.water_temp_target);
}

void AquaTargetTemperatureNumber::control(float value) {
  auto *p = this->parent_->proxy();
  if (value > p->get_max_water_temperature() || value < p->get_absence_water_temperature()) {
    ESP_LOGW(TAG, "Target temperature %.1f outside of [%.1f, %.1f], ignored", value,
             p->get_absence_water_temperature(), p->get_max_water_temperature());
    return;
  }
  p->set_water_temp_target(value);
  this->publish_state(value);
}
#endif

#ifdef USE_SWITCH
void AquaSwitch::setup() {
  // only the PV flags are restorable; the others mirror the HMI state
  if (this->type_ == SwitchType::PV_HEAT_PUMP || this->type_ == SwitchType::PV_HEAT_ELEMENT) {
    auto initial = this->get_initial_state_with_restore_mode();
    this->write_state(initial.has_value() ? *initial : false);
  }
}

void AquaSwitch::on_hmi_update(const HmiSnapshot &hmi) {
  int v = -1;
  if (this->type_ == SwitchType::HEATING_ELEMENT)
    v = hmi.heating_element_enabled;
  else if (this->type_ == SwitchType::EMERGENCY_MODE)
    v = hmi.emergency_mode;
  if (v >= 0 && (!this->synced_ || (v != 0) != this->state)) {
    this->synced_ = true;
    this->publish_state(v != 0);
  }
}

void AquaSwitch::write_state(bool state) {
  auto *p = this->parent_->proxy();
  switch (this->type_) {
    case SwitchType::HEATING_ELEMENT:
      p->set_heating_element_enabled(state);
      break;
    case SwitchType::EMERGENCY_MODE:
      p->set_emergency_mode_enabled(state);
      break;
    case SwitchType::PV_HEAT_PUMP:
      p->set_pv_mode_heat_pump(state);
      break;
    case SwitchType::PV_HEAT_ELEMENT:
      p->set_pv_mode_heat_element(state);
      break;
  }
  this->publish_state(state);
}
#endif

#ifdef USE_BUTTON
void AquaResetOverridesButton::press_action() {
  ESP_LOGI(TAG, "Resetting all overrides");
  this->parent_->proxy()->reset_overrides();
}
#endif

#ifdef USE_CLIMATE
climate::ClimateTraits AquaClimate::traits() {
  climate::ClimateTraits t;
  t.add_feature_flags(climate::CLIMATE_SUPPORTS_CURRENT_TEMPERATURE | climate::CLIMATE_SUPPORTS_ACTION);
  t.set_supported_modes({climate::CLIMATE_MODE_OFF, climate::CLIMATE_MODE_AUTO, climate::CLIMATE_MODE_HEAT});
  t.set_supported_presets({climate::CLIMATE_PRESET_NONE, climate::CLIMATE_PRESET_BOOST, climate::CLIMATE_PRESET_AWAY});
  return t;
}

void AquaClimate::on_hmi_update(const HmiSnapshot &hmi) {
  bool changed = false;
  if (!std::isnan(hmi.water_temp_target) && this->target_temperature != hmi.water_temp_target) {
    this->target_temperature = hmi.water_temp_target;
    changed = true;
  }
  climate::ClimateMode mode = this->mode;
  climate::ClimatePreset preset = climate::CLIMATE_PRESET_NONE;
  switch (hmi.operation_mode) {
    case msg::OM_ECO_INACTIVE:
      mode = climate::CLIMATE_MODE_OFF;
      break;
    case msg::OM_ECO_ACTIVE:
      mode = climate::CLIMATE_MODE_HEAT;
      break;
    case msg::OM_BOOST:
      mode = climate::CLIMATE_MODE_AUTO;
      preset = climate::CLIMATE_PRESET_BOOST;
      break;
    case msg::OM_ABSENCE:
      mode = climate::CLIMATE_MODE_AUTO;
      preset = climate::CLIMATE_PRESET_AWAY;
      break;
    case msg::OM_AUTO:
    default:
      mode = climate::CLIMATE_MODE_AUTO;
      break;
  }
  if (mode != this->mode) {
    this->mode = mode;
    changed = true;
  }
  if (!this->preset.has_value() || *this->preset != preset) {
    this->set_preset_(preset);
    changed = true;
  }
  if (changed)
    this->publish_state();
}

void AquaClimate::on_main_update(float water_temperature, bool heating) {
  const auto action = heating ? climate::CLIMATE_ACTION_HEATING : climate::CLIMATE_ACTION_IDLE;
  const bool temp_changed = !std::isnan(water_temperature) && water_temperature != this->current_temperature;
  if (temp_changed || action != this->action) {
    if (temp_changed)
      this->current_temperature = water_temperature;
    this->action = action;
    this->publish_state();
  }
}

void AquaClimate::control(const climate::ClimateCall &call) {
  auto *p = this->parent_->proxy();
  if (call.get_target_temperature().has_value()) {
    const float t = *call.get_target_temperature();
    if (t <= p->get_max_water_temperature() && t >= p->get_absence_water_temperature()) {
      p->set_water_temp_target(t);
      this->target_temperature = t;
    }
  }

  std::optional<msg::HMIOperationMode> om;
  if (call.get_preset().has_value()) {
    switch (*call.get_preset()) {
      case climate::CLIMATE_PRESET_BOOST:
        om = msg::OM_BOOST;
        break;
      case climate::CLIMATE_PRESET_AWAY:
        om = msg::OM_ABSENCE;
        break;
      default:
        break;  // NONE: fall through to the (current or requested) mode below
    }
    this->set_preset_(*call.get_preset());
  }
  if (!om.has_value() && (call.get_mode().has_value() || call.get_preset().has_value())) {
    const auto mode = call.get_mode().has_value() ? *call.get_mode() : this->mode;
    switch (mode) {
      case climate::CLIMATE_MODE_OFF:
        om = msg::OM_ECO_INACTIVE;
        break;
      case climate::CLIMATE_MODE_HEAT:
        om = msg::OM_ECO_ACTIVE;
        break;
      default:
        om = msg::OM_AUTO;
        break;
    }
    this->mode = mode;
    if (call.get_mode().has_value())
      this->set_preset_(climate::CLIMATE_PRESET_NONE);
  }
  if (om.has_value())
    p->set_operation_mode(om);
  this->publish_state();
}
#endif

}  // namespace aquamqtt
}  // namespace esphome
