#include "state_proxy.h"

#include "proto_Factory.h"

namespace esphome {
namespace aquamqtt {

const char *override_mode_str(OverrideMode mode) {
  namespace mq = ::atlantic::mqtt;
  switch (mode) {
    case AM_MODE_STANDARD:
      return mq::ENUM_AQUAMQTT_OVERRIDE_MODE_DEFAULT;
    case AM_MODE_PV_HP_ONLY:
      return mq::ENUM_AQUAMQTT_OVERRIDE_MODE_HP_ONLY;
    case AM_MODE_PV_HE_ONLY:
      return mq::ENUM_AQUAMQTT_OVERRIDE_MODE_HE_ONLY;
    case AM_MODE_PV_FULL:
      return mq::ENUM_AQUAMQTT_OVERRIDE_MODE_PV_FULL;
    default:
      return mq::ENUM_UNKNOWN;
  }
}

size_t StateProxy::copy_frame(uint8_t frame_id, uint8_t *buffer, msg::ProtocolVersion &version,
                              msg::ProtocolChecksum &type) {
  size_t length = this->state_->copy_frame(frame_id, buffer, version, type);
  if (length == 0 || !this->mitm_)
    return length;
  if (frame_id == msg::HMI_MESSAGE_IDENTIFIER) {
    this->apply_hmi_overrides_(buffer, version);
  } else if (frame_id == msg::MAIN_MESSAGE_IDENTIFIER) {
    this->apply_main_overrides_(buffer, version);
  }
  return length;
}

void StateProxy::apply_hmi_overrides_(uint8_t *buffer, msg::ProtocolVersion version) const {
  Lock l(this->mutex_);
  auto message = msg::createHmiMessageFromBuffer(version, buffer);

  switch (this->current_override_mode_()) {
    case AM_MODE_PV_HP_ONLY:
      message->setAttr(msg::HMI_ATTR_U8::STATE_INSTALLATION_MODE, msg::HMIInstallation::INST_HP_ONLY);
      message->setAttr(msg::HMI_ATTR_U8::OPERATION_TYPE, msg::HMIOperationType::OT_ALWAYS_ON);
      if (version == msg::PROTOCOL_ODYSSEE) {
        // Odyssee has no option to disable the heat element: use ECO ACTIVE (forbids the heat element)
        // together with the maximum target temperature.
        message->setAttr(msg::HMI_ATTR_U8::OPERATION_MODE, msg::HMIOperationMode::OM_ECO_ACTIVE);
      } else {
        message->setAttr(msg::HMI_ATTR_U8::OPERATION_MODE, msg::HMIOperationMode::OM_ECO_INACTIVE);
      }
      message->setAttr(msg::HMI_ATTR_FLOAT::WATER_TARGET_TEMPERATURE, this->max_water_temp_);
      message->setAttr(msg::HMI_ATTR_BOOL::EMERGENCY_MODE_ENABLED, false);
      message->setAttr(msg::HMI_ATTR_BOOL::HEATING_ELEMENT_ALLOWED, false);
      break;
    case AM_MODE_PV_HE_ONLY:
      message->setAttr(msg::HMI_ATTR_U8::STATE_INSTALLATION_MODE, msg::HMIInstallation::INST_HP_ONLY);
      message->setAttr(msg::HMI_ATTR_U8::OPERATION_TYPE, msg::HMIOperationType::OT_ALWAYS_ON);
      message->setAttr(msg::HMI_ATTR_U8::OPERATION_MODE, msg::HMIOperationMode::OM_ECO_INACTIVE);
      message->setAttr(msg::HMI_ATTR_FLOAT::WATER_TARGET_TEMPERATURE, this->max_water_temp_);
      message->setAttr(msg::HMI_ATTR_BOOL::EMERGENCY_MODE_ENABLED, true);
      message->setAttr(msg::HMI_ATTR_BOOL::HEATING_ELEMENT_ALLOWED, true);
      break;
    case AM_MODE_PV_FULL:
      message->setAttr(msg::HMI_ATTR_U8::STATE_INSTALLATION_MODE, msg::HMIInstallation::INST_HP_ONLY);
      message->setAttr(msg::HMI_ATTR_U8::OPERATION_TYPE, msg::HMIOperationType::OT_ALWAYS_ON);
      message->setAttr(msg::HMI_ATTR_U8::OPERATION_MODE, msg::HMIOperationMode::OM_BOOST);
      message->setAttr(msg::HMI_ATTR_FLOAT::WATER_TARGET_TEMPERATURE, this->max_water_temp_);
      break;
    case AM_MODE_STANDARD:
    default:
      if (this->target_temperature_.has_value() && *this->target_temperature_ <= this->max_water_temp_ &&
          *this->target_temperature_ >= this->absence_water_temp_) {
        message->setAttr(msg::HMI_ATTR_FLOAT::WATER_TARGET_TEMPERATURE, *this->target_temperature_);
      }
      if (this->installation_mode_.has_value())
        message->setAttr(msg::HMI_ATTR_U8::STATE_INSTALLATION_MODE, *this->installation_mode_);
      if (this->fan_exhaust_mode_.has_value())
        message->setAttr(msg::HMI_ATTR_U8::CONFIG_FAN_EXHAUST, *this->fan_exhaust_mode_);
      if (this->airduct_config_.has_value())
        message->setAttr(msg::HMI_ATTR_U8::CONFIG_AIRDUCT, *this->airduct_config_);
      if (this->operation_mode_.has_value()) {
        message->setAttr(msg::HMI_ATTR_U8::OPERATION_MODE, *this->operation_mode_);
        // BOOST / ABSENCE override the target temperature
        if (*this->operation_mode_ == msg::HMIOperationMode::OM_BOOST) {
          message->setAttr(msg::HMI_ATTR_FLOAT::WATER_TARGET_TEMPERATURE, this->max_water_temp_);
        } else if (*this->operation_mode_ == msg::HMIOperationMode::OM_ABSENCE) {
          message->setAttr(msg::HMI_ATTR_FLOAT::WATER_TARGET_TEMPERATURE, this->absence_water_temp_);
        }
      }
      if (this->operation_type_.has_value())
        message->setAttr(msg::HMI_ATTR_U8::OPERATION_TYPE, *this->operation_type_);
      if (this->heating_element_enabled_.has_value())
        message->setAttr(msg::HMI_ATTR_BOOL::HEATING_ELEMENT_ALLOWED, *this->heating_element_enabled_);
      if (this->emergency_mode_enabled_.has_value())
        message->setAttr(msg::HMI_ATTR_BOOL::EMERGENCY_MODE_ENABLED, *this->emergency_mode_enabled_);
      break;
  }

  // if a valid time is known (ESPHome time component), override time and date in the hmi message
  if (this->override_time_ && this->time_set_) {
    message->setAttr(msg::HMI_ATTR_U8::TIME_HOURS, this->t_hour_);
    message->setAttr(msg::HMI_ATTR_U8::TIME_MINUTES, this->t_min_);
    message->setAttr(msg::HMI_ATTR_U8::TIME_SECONDS, this->t_sec_);
    message->setAttr(msg::HMI_ATTR_U8::DATE_DAY, this->t_day_);
    message->setDateMonthAndYear(this->t_month_, this->t_year_);
  }
}

void StateProxy::apply_main_overrides_(uint8_t *buffer, msg::ProtocolVersion version) const {
  Lock l(this->mutex_);
  auto message = msg::createMainMessageFromBuffer(version, buffer);
  // let the hmi show the pv icon when the heat element pv flag is enabled
  if (this->pv_heat_element_)
    message->setAttr(msg::MAIN_ATTR_BOOL::STATE_PV, true);
  // let the hmi show the solar icon when the heat pump pv flag is enabled
  if (this->pv_heat_pump_)
    message->setAttr(msg::MAIN_ATTR_BOOL::STATE_SOLAR, true);
}

#define AQUA_SETTER(name, member, type) \
  void StateProxy::name(type v) { \
    { \
      Lock l(this->mutex_); \
      this->member = v; \
    } \
    this->mark_dirty_(DIRTY_HMI); \
  }

AQUA_SETTER(set_operation_mode, operation_mode_, std::optional<msg::HMIOperationMode>)
AQUA_SETTER(set_operation_type, operation_type_, std::optional<msg::HMIOperationType>)
AQUA_SETTER(set_installation_mode, installation_mode_, std::optional<msg::HMIInstallation>)
AQUA_SETTER(set_water_temp_target, target_temperature_, std::optional<float>)
AQUA_SETTER(set_heating_element_enabled, heating_element_enabled_, std::optional<bool>)
AQUA_SETTER(set_emergency_mode_enabled, emergency_mode_enabled_, std::optional<bool>)
AQUA_SETTER(set_fan_exhaust_mode, fan_exhaust_mode_, std::optional<msg::HMIFanExhaust>)
AQUA_SETTER(set_airduct_config, airduct_config_, std::optional<msg::HMIAirDuctConfig>)
#undef AQUA_SETTER

void StateProxy::set_pv_mode_heat_pump(bool enabled) {
  {
    Lock l(this->mutex_);
    this->pv_heat_pump_ = enabled;
  }
  this->mark_dirty_(DIRTY_HMI | DIRTY_MAIN);
}

void StateProxy::set_pv_mode_heat_element(bool enabled) {
  {
    Lock l(this->mutex_);
    this->pv_heat_element_ = enabled;
  }
  this->mark_dirty_(DIRTY_HMI | DIRTY_MAIN);
}

void StateProxy::reset_overrides() {
  {
    Lock l(this->mutex_);
    this->operation_mode_.reset();
    this->target_temperature_.reset();
    this->operation_type_.reset();
    this->installation_mode_.reset();
    this->fan_exhaust_mode_.reset();
    this->airduct_config_.reset();
    this->emergency_mode_enabled_.reset();
    this->heating_element_enabled_.reset();
  }
  this->mark_dirty_(DIRTY_HMI);
}

void StateProxy::update_time(uint8_t seconds, uint8_t minutes, uint8_t hours, uint8_t day, uint8_t month,
                             uint16_t year) {
  Lock l(this->mutex_);
  this->t_sec_ = seconds;
  this->t_min_ = minutes;
  this->t_hour_ = hours;
  this->t_day_ = day;
  this->t_month_ = month;
  this->t_year_ = year;
  this->time_set_ = true;
}

OverrideMode StateProxy::current_override_mode_() const {
  if (this->pv_heat_element_ && this->pv_heat_pump_)
    return AM_MODE_PV_FULL;
  if (this->pv_heat_pump_)
    return AM_MODE_PV_HP_ONLY;
  if (this->pv_heat_element_)
    return AM_MODE_PV_HE_ONLY;
  return AM_MODE_STANDARD;
}

bool StateProxy::is_pv_mode_heat_pump() const {
  Lock l(this->mutex_);
  return this->pv_heat_pump_;
}

bool StateProxy::is_pv_mode_heat_element() const {
  Lock l(this->mutex_);
  return this->pv_heat_element_;
}

OverrideMode StateProxy::get_override_mode() const {
  Lock l(this->mutex_);
  return this->current_override_mode_();
}

ActiveOverrides StateProxy::get_active_overrides() const {
  Lock l(this->mutex_);
  if (!this->mitm_)
    return ActiveOverrides{};
  switch (this->current_override_mode_()) {
    case AM_MODE_PV_HP_ONLY:
    case AM_MODE_PV_HE_ONLY:
      return ActiveOverrides{true, true, true, true, true, true, false, false};
    case AM_MODE_PV_FULL:
      return ActiveOverrides{true, true, true, false, false, true, false, false};
    case AM_MODE_STANDARD:
    default:
      return ActiveOverrides{this->operation_mode_.has_value(),          this->operation_type_.has_value(),
                             this->target_temperature_.has_value(),      this->heating_element_enabled_.has_value(),
                             this->emergency_mode_enabled_.has_value(),  this->installation_mode_.has_value(),
                             this->fan_exhaust_mode_.has_value(),        this->airduct_config_.has_value()};
  }
}

}  // namespace aquamqtt
}  // namespace esphome
