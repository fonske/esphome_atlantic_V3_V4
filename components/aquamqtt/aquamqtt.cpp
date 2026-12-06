#include "aquamqtt.h"

#include <cinttypes>
#include <cmath>
#include <cstdio>

#include "esphome/core/log.h"

#include "proto_Factory.h"

namespace esphome {
namespace aquamqtt {

static const char *const TAG = "aquamqtt";
static constexpr uint32_t BUS_TASK_STACK = 4096;

void AquaMQTTComponent::setup() {
  this->proxy_.set_mitm(this->is_mitm());

  if (this->is_mitm()) {
    // reads 194 from the hmi controller, writes 193, 67, (217) and 74 to the hmi controller
    this->hmi_task_ = new HMITask(this->hmi_uart_, this->hmi_tx_enable_, &this->state_, &this->proxy_);  // NOLINT
    // reads 193, 67, (217) and 74 from the main controller, writes 194 to the main controller
    this->controller_task_ =
        new ControllerTask(this->main_uart_, this->main_tx_enable_, &this->state_, &this->proxy_);  // NOLINT
    this->hmi_task_->start(BUS_TASK_STACK, this->task_priority_);
    this->controller_task_->start(BUS_TASK_STACK, this->task_priority_);
  } else {
    this->listener_task_ = new ListenerTask(this->listener_uart_, &this->state_, &this->proxy_);  // NOLINT
    this->listener_task_->start(BUS_TASK_STACK, this->task_priority_);
  }

  this->pub_text_(T_AQUAMQTT_MODE, this->is_mitm() ? ::atlantic::mqtt::ENUM_AQUAMQTT_MODE_MITM
                                                    : ::atlantic::mqtt::ENUM_AQUAMQTT_MODE_LISTENER);
  this->pub_text_(T_PROTOCOL_VERSION, msg::protocolVersionStr(msg::PROTOCOL_UNKNOWN));
}

void AquaMQTTComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "AquaMQTT (ESPHome port):");
  ESP_LOGCONFIG(TAG, "  Mode: %s", this->is_mitm() ? "MITM" : "LISTENER");
  ESP_LOGCONFIG(TAG, "  Max water temperature: %.1f °C", this->proxy_.get_max_water_temperature());
  ESP_LOGCONFIG(TAG, "  Absence water temperature: %.1f °C", this->proxy_.get_absence_water_temperature());
  ESP_LOGCONFIG(TAG, "  Override HMI time/date: %s", YESNO(this->proxy_.is_override_time()));
  if (this->is_mitm()) {
    LOG_PIN("  HMI TX enable pin: ", this->hmi_tx_enable_);
    LOG_PIN("  Main TX enable pin: ", this->main_tx_enable_);
  }
  ESP_LOGCONFIG(TAG, "  Protocol: %s", msg::protocolVersionStr(this->state_.get_version()));
  LOG_UPDATE_INTERVAL(this);
}

void AquaMQTTComponent::loop() {
  // feed current wall-clock time into the HMI override (replaces NTP/RTC handler of the original firmware)
#ifdef USE_TIME
  if (this->time_ != nullptr && this->proxy_.is_override_time() && millis() - this->last_time_update_ >= 1000) {
    this->last_time_update_ = millis();
    ESPTime now = this->time_->now();
    if (now.is_valid()) {
      this->proxy_.update_time(now.second, now.minute, now.hour, now.day_of_month, now.month, now.year);
    }
  }
#endif

  const uint32_t dirty = this->state_.dirty.exchange(0);
  if (dirty == 0)
    return;
  if (dirty & DIRTY_HMI)
    this->process_hmi_();
  if (dirty & DIRTY_MAIN)
    this->process_main_();
  if (dirty & DIRTY_ENERGY)
    this->process_energy_();
  if (dirty & DIRTY_EXTRA)
    this->process_extra_();
  if (dirty & DIRTY_ERROR)
    this->process_error_();
}

void AquaMQTTComponent::update() {
  this->publish_stats_();
  this->publish_overrides_();
}

// ---------------------------------------------------------------------------------------------------------------------
// publishing helpers (only publish on change)
// ---------------------------------------------------------------------------------------------------------------------

void AquaMQTTComponent::pub_sensor_(uint8_t id, float value) {
#ifdef USE_SENSOR
  auto *s = this->sensors_[id];
  if (s == nullptr)
    return;
  if (s->has_state() && s->get_raw_state() == value)
    return;
  s->publish_state(value);
#endif
}

void AquaMQTTComponent::pub_binary_(uint8_t id, bool value) {
#ifdef USE_BINARY_SENSOR
  auto *s = this->binary_sensors_[id];
  if (s != nullptr)
    s->publish_state(value);  // binary sensors de-duplicate themselves
#endif
}

void AquaMQTTComponent::pub_text_(uint8_t id, const std::string &value) {
#ifdef USE_TEXT_SENSOR
  auto *s = this->text_sensors_[id];
  if (s == nullptr)
    return;
  if (s->has_state() && s->get_state() == value)
    return;
  s->publish_state(value);
#endif
}

// ---------------------------------------------------------------------------------------------------------------------
// 194 - HMI
// ---------------------------------------------------------------------------------------------------------------------

void AquaMQTTComponent::process_hmi_() {
  msg::ProtocolVersion version;
  msg::ProtocolChecksum checksum;
  // effective HMI frame, i.e. including our overrides in MITM mode
  if (this->proxy_.copy_frame(msg::HMI_MESSAGE_IDENTIFIER, this->buf_, version, checksum) == 0)
    return;
  this->pub_text_(T_PROTOCOL_VERSION, msg::protocolVersionStr(version));

  auto m = msg::createHmiMessageFromBuffer(version, this->buf_);
  using A8 = msg::HMI_ATTR_U8;
  using A16 = msg::HMI_ATTR_U16;
  using AB = msg::HMI_ATTR_BOOL;
  using AF = msg::HMI_ATTR_FLOAT;
  using AS = msg::HMI_ATTR_STR;

  HmiSnapshot snap;
  snap.valid = true;

  if (m->hasAttr(AF::WATER_TARGET_TEMPERATURE)) {
    snap.water_temp_target = m->getAttr(AF::WATER_TARGET_TEMPERATURE);
    this->pub_sensor_(S_WATER_TEMPERATURE_TARGET, snap.water_temp_target);
  }
  if (m->hasAttr(A8::OPERATION_MODE)) {
    snap.operation_mode = static_cast<int8_t>(m->getAttr(A8::OPERATION_MODE));
    this->pub_text_(T_OPERATION_MODE, msg::operationModeStr(static_cast<msg::HMIOperationMode>(snap.operation_mode)));
  }
  if (m->hasAttr(A8::OPERATION_TYPE)) {
    snap.operation_type = static_cast<int8_t>(m->getAttr(A8::OPERATION_TYPE));
    this->pub_text_(T_OPERATION_TYPE, msg::operationTypeStr(static_cast<msg::HMIOperationType>(snap.operation_type)));
  }

  char tmp[40];
  if (m->hasAttr(A8::TIME_HOURS) && m->hasAttr(A8::TIME_MINUTES)) {
    if (m->hasAttr(A8::TIME_SECONDS)) {
      snprintf(tmp, sizeof(tmp), "%02u:%02u:%02u", m->getAttr(A8::TIME_HOURS), m->getAttr(A8::TIME_MINUTES),
               m->getAttr(A8::TIME_SECONDS));
    } else {
      snprintf(tmp, sizeof(tmp), "%02u:%02u", m->getAttr(A8::TIME_HOURS), m->getAttr(A8::TIME_MINUTES));
    }
    this->pub_text_(T_TIME, tmp);
  }
  if (m->hasAttr(A16::DATE_YEAR) && m->hasAttr(A8::DATE_MONTH) && m->hasAttr(A8::DATE_DAY)) {
    snprintf(tmp, sizeof(tmp), "%u.%u.%u", m->getAttr(A8::DATE_DAY), m->getAttr(A8::DATE_MONTH),
             m->getAttr(A16::DATE_YEAR));
    this->pub_text_(T_DATE, tmp);
  }
  if (m->hasAttr(A8::VERSION_HMI_ASCII))
    this->pub_text_(T_HMI_VERSION, std::string(1, static_cast<char>(m->getAttr(A8::VERSION_HMI_ASCII))));

  if (m->hasAttr(AB::EMERGENCY_MODE_ENABLED)) {
    bool v = m->getAttr(AB::EMERGENCY_MODE_ENABLED);
    snap.emergency_mode = v;
    this->pub_binary_(B_EMERGENCY_MODE, v);
  }
  if (m->hasAttr(AB::HEATING_ELEMENT_ALLOWED)) {
    bool v = m->getAttr(AB::HEATING_ELEMENT_ALLOWED);
    snap.heating_element_enabled = v;
    this->pub_binary_(B_HEATING_ELEMENT_ENABLED, v);
  }
  if (m->hasAttr(AB::PV_INPUT_ALLOWED))
    this->pub_binary_(B_PV_INPUT_ACTIVATED, m->getAttr(AB::PV_INPUT_ALLOWED));
  if (m->hasAttr(A8::STATE_SETUP))
    this->pub_text_(T_SETUP_STATE, msg::setupStr(static_cast<msg::HMISetup>(m->getAttr(A8::STATE_SETUP))));
  if (m->hasAttr(A8::ANTI_LEGIONELLA_CYCLES))
    this->pub_sensor_(S_ANTI_LEGIONELLA_PER_MONTH, m->getAttr(A8::ANTI_LEGIONELLA_CYCLES));
  if (m->hasAttr(A8::CONFIG_AIRDUCT)) {
    snap.airduct = m->getAttr(A8::CONFIG_AIRDUCT);
    this->pub_text_(T_AIRDUCT_CONFIG, msg::airDuctConfigStr(static_cast<msg::HMIAirDuctConfig>(snap.airduct)));
  }
  if (m->hasAttr(A8::STATE_TEST))
    this->pub_text_(T_TEST_MODE, msg::testModeStr(static_cast<msg::HMITestMode>(m->getAttr(A8::STATE_TEST))));
  if (m->hasAttr(A8::STATE_INSTALLATION_MODE)) {
    snap.installation = m->getAttr(A8::STATE_INSTALLATION_MODE);
    this->pub_text_(T_INSTALLATION_CONFIG,
                    msg::installationModeStr(static_cast<msg::HMIInstallation>(snap.installation)));
  }
  if (m->hasAttr(A8::CONFIG_FAN_EXHAUST)) {
    snap.fan_exhaust = m->getAttr(A8::CONFIG_FAN_EXHAUST);
    this->pub_text_(T_FAN_EXHAUST_CONFIG, msg::exhaustModeStr(static_cast<msg::HMIFanExhaust>(snap.fan_exhaust)));
  }
  if (m->hasAttr(AS::TIMER_WINDOW_A)) {
    m->getAttr(AS::TIMER_WINDOW_A, tmp);
    this->pub_text_(T_TIMER_WINDOW_A, tmp);
  }
  if (m->hasAttr(AS::TIMER_WINDOW_B)) {
    m->getAttr(AS::TIMER_WINDOW_B, tmp);
    this->pub_text_(T_TIMER_WINDOW_B, tmp);
  }

  // the HMI browses the error history by requesting error ids; log what it asks for
  if (m->hasAttr(A8::HMI_ERROR_ID_REQUESTED) && m->hasAttr(A8::HMI_ERROR_NO_REQUESTED)) {
    uint8_t id = m->getAttr(A8::HMI_ERROR_ID_REQUESTED);
    if (id != 0 && id != this->last_error_request_id_) {
      ESP_LOGD(TAG, "HMI requested error #%u (error number %u)", id, m->getAttr(A8::HMI_ERROR_NO_REQUESTED));
    }
    this->last_error_request_id_ = id;
  }

  this->hmi_ = snap;
  for (auto *l : this->listeners_)
    l->on_hmi_update(snap);
}

// ---------------------------------------------------------------------------------------------------------------------
// 193 - main controller status
// ---------------------------------------------------------------------------------------------------------------------

void AquaMQTTComponent::process_main_() {
  msg::ProtocolVersion version;
  msg::ProtocolChecksum checksum;
  if (this->proxy_.copy_frame(msg::MAIN_MESSAGE_IDENTIFIER, this->buf_, version, checksum) == 0)
    return;
  this->pub_text_(T_PROTOCOL_VERSION, msg::protocolVersionStr(version));

  auto m = msg::createMainMessageFromBuffer(version, this->buf_);
  using F = msg::MAIN_ATTR_FLOAT;
  using B = msg::MAIN_ATTR_BOOL;
  using U8 = msg::MAIN_ATTR_U8;
  using U16 = msg::MAIN_ATTR_U16;

  struct FMap {
    F attr;
    uint8_t id;
  };
  static const FMap FLOATS[] = {
      {F::WATER_TEMPERATURE, S_WATER_TEMPERATURE},
      {F::WATER_LOWER_TEMPERATURE, S_WATER_TEMPERATURE_LOWER},
      {F::WATER_UPPER_TEMPERATURE, S_WATER_TEMPERATURE_UPPER},
      {F::AIR_TEMPERATURE, S_SUPPLY_AIR_TEMPERATURE},
      {F::EVAPORATOR_UPPER_TEMPERATURE, S_EVAPORATOR_UPPER_AIR_TEMPERATURE},
      {F::EVAPORATOR_LOWER_TEMPERATURE, S_EVAPORATOR_LOWER_AIR_TEMPERATURE},
      {F::COMPRESSOR_OUTLET_TEMPERATURE, S_COMPRESSOR_OUTLET_TEMPERATURE},
      {F::FAN_SPEED_PWM, S_FAN_PWM},
  };
  for (const auto &e : FLOATS) {
    if (m->hasAttr(e.attr))
      this->pub_sensor_(e.id, m->getAttr(e.attr));
  }

  struct BMap {
    B attr;
    uint8_t id;
  };
  static const BMap BOOLS[] = {
      {B::STATE_HEATPUMP, B_STATE_HEAT_PUMP},
      {B::STATE_HEATING_ELEMENT, B_STATE_HEATING_ELEMENT},
      {B::STATE_BOILER_BACKUP, B_STATE_EXT_BOILER},
      {B::STATE_FAN, B_STATE_FAN},
      {B::STATE_DEFROST, B_STATE_DEFROST},
      {B::STATE_PV, B_STATE_PV},
      {B::STATE_SOLAR, B_STATE_SOLAR},
      {B::CAPABILITY_HAS_HEAT_EXCHANGER, B_CAPABILITY_HEAT_EXCHANGER},
      {B::CAPABILITY_HAS_CIRCULATION, B_CAPABILITY_CIRCULATION},
      {B::CAPABILITY_HAS_PV_INPUT, B_CAPABILITY_PV_INPUT},
      {B::CAPABILITY_HAS_COMMUNICATION, B_CAPABILITY_COMMUNICATION},
      {B::CAPABILITY_HAS_ANTI_DRY_HEATING, B_CAPABILITY_ANTI_DRY_HEATING},
  };
  for (const auto &e : BOOLS) {
    if (m->hasAttr(e.attr))
      this->pub_binary_(e.id, m->getAttr(e.attr));
  }

  struct U8Map {
    U8 attr;
    uint8_t id;
  };
  static const U8Map U8S[] = {
      {U8::ERROR_CODE, S_ERROR_CODE},
      {U8::SETTING_FAN_PWM_FIRST, S_SETTING_FAN_PWM_1},
      {U8::SETTING_FAN_PWM_SECOND, S_SETTING_FAN_PWM_2},
      {U8::SETTING_FAN_PWM_THIRD, S_SETTING_FAN_PWM_3},
      {U8::SETTING_MIN_TARGET_WATER_TEMPERATURE, S_SETTING_MIN_TARGET_TEMPERATURE},
      {U8::SETTING_LEGIONELLA_TARGET_WATER_TEMPERATURE, S_SETTING_LEGIONELLA_TEMPERATURE},
  };
  for (const auto &e : U8S) {
    if (m->hasAttr(e.attr))
      this->pub_sensor_(e.id, m->getAttr(e.attr));
  }
  if (m->hasAttr(U16::SETTING_HEAT_ELEMENT_WATTAGE))
    this->pub_sensor_(S_SETTING_HEAT_ELEMENT_WATTAGE, m->getAttr(U16::SETTING_HEAT_ELEMENT_WATTAGE));
  if (m->hasAttr(U16::SETTING_BOILER_CAPACITY))
    this->pub_sensor_(S_SETTING_BOILER_CAPACITY, m->getAttr(U16::SETTING_BOILER_CAPACITY));
  if (m->hasAttr(U8::SETTING_BRAND))
    this->pub_text_(T_BOILER_BRAND, msg::brandStr(static_cast<msg::MAINBrands>(m->getAttr(U8::SETTING_BRAND))));
  if (m->hasAttr(U8::VERSION_CONTROLLER_ASCII))
    this->pub_text_(T_MAIN_VERSION, std::string(1, static_cast<char>(m->getAttr(U8::VERSION_CONTROLLER_ASCII))));

  const float water = m->hasAttr(F::WATER_TEMPERATURE) ? m->getAttr(F::WATER_TEMPERATURE) : NAN;
  const bool heating = (m->hasAttr(B::STATE_HEATPUMP) && m->getAttr(B::STATE_HEATPUMP)) ||
                       (m->hasAttr(B::STATE_HEATING_ELEMENT) && m->getAttr(B::STATE_HEATING_ELEMENT)) ||
                       (m->hasAttr(B::STATE_BOILER_BACKUP) && m->getAttr(B::STATE_BOILER_BACKUP));
  for (auto *l : this->listeners_)
    l->on_main_update(water, heating);
}

// ---------------------------------------------------------------------------------------------------------------------
// 67 - energy / diagnostics
// ---------------------------------------------------------------------------------------------------------------------

void AquaMQTTComponent::process_energy_() {
  msg::ProtocolVersion version;
  msg::ProtocolChecksum checksum;
  if (this->proxy_.copy_frame(msg::ENERGY_MESSAGE_IDENTIFIER, this->buf_, version, checksum) == 0)
    return;
  auto m = msg::createEnergyMessageFromBuffer(version, this->buf_);
  using U16 = msg::ENERGY_ATTR_U16;
  using U32 = msg::ENERGY_ATTR_U32;
  using U64 = msg::ENERGY_ATTR_U64;
  using I8 = msg::ENERGY_ATTR_I8;

  if (m->hasAttr(U32::TOTAL_HEATPUMP_HOURS))
    this->pub_sensor_(S_TOTAL_HEAT_PUMP_HOURS, m->getAttr(U32::TOTAL_HEATPUMP_HOURS));
  if (m->hasAttr(U32::TOTAL_HEATING_ELEMENT_HOURS))
    this->pub_sensor_(S_TOTAL_HEATING_ELEMENT_HOURS, m->getAttr(U32::TOTAL_HEATING_ELEMENT_HOURS));
  if (m->hasAttr(U32::TOTAL_HOURS))
    this->pub_sensor_(S_TOTAL_HOURS, m->getAttr(U32::TOTAL_HOURS));
  if (m->hasAttr(U64::TOTAL_ENERGY))
    this->pub_sensor_(S_TOTAL_ENERGY, static_cast<float>(m->getAttr(U64::TOTAL_ENERGY)));
  if (m->hasAttr(U16::POWER_HEATPUMP))
    this->pub_sensor_(S_POWER_HEAT_PUMP, m->getAttr(U16::POWER_HEATPUMP));
  if (m->hasAttr(U16::POWER_HEATELEMENT))
    this->pub_sensor_(S_POWER_HEATING_ELEMENT, m->getAttr(U16::POWER_HEATELEMENT));
  if (m->hasAttr(U16::POWER_TOTAL))
    this->pub_sensor_(S_POWER_TOTAL, m->getAttr(U16::POWER_TOTAL));
  if (m->hasAttr(U16::WATER_TOTAL))
    this->pub_sensor_(S_TOTAL_WATER_PRODUCTION, m->getAttr(U16::WATER_TOTAL));

  struct IMap {
    I8 attr;
    uint8_t id;
  };
  static const IMap DIAG[] = {
      {I8::DIAG_AIR_TEMP_MAX, S_DIAG_AIR_TEMP_MAX},
      {I8::DIAG_AIR_TEMP_MIN, S_DIAG_AIR_TEMP_MIN},
      {I8::DIAG_EVA_UPPER_AIR_TEMP_MAX, S_DIAG_EVA_UPPER_TEMP_MAX},
      {I8::DIAG_EVA_UPPER_AIR_TEMP_MIN, S_DIAG_EVA_UPPER_TEMP_MIN},
      {I8::DIAG_EVA_LOWER_AIR_TEMP_MAX, S_DIAG_EVA_LOWER_TEMP_MAX},
      {I8::DIAG_EVA_LOWER_AIR_TEMP_MIN, S_DIAG_EVA_LOWER_TEMP_MIN},
      {I8::DIAG_COMPRESSOR_TEMP_MAX, S_DIAG_COMPRESSOR_TEMP_MAX},
      {I8::DIAG_COMPRESSOR_TEMP_MIN, S_DIAG_COMPRESSOR_TEMP_MIN},
      {I8::DIAG_WATER_TEMP_MAX, S_DIAG_WATER_TEMP_MAX},
      {I8::DIAG_WATER_TEMP_MIN, S_DIAG_WATER_TEMP_MIN},
  };
  for (const auto &e : DIAG) {
    if (m->hasAttr(e.attr))
      this->pub_sensor_(e.id, m->getAttr(e.attr));
  }
}

// ---------------------------------------------------------------------------------------------------------------------
// 217 - extra (odyssee only)
// ---------------------------------------------------------------------------------------------------------------------

void AquaMQTTComponent::process_extra_() {
  msg::ProtocolVersion version;
  msg::ProtocolChecksum checksum;
  if (this->proxy_.copy_frame(msg::EXTRA_MESSAGE_IDENTIFIER, this->buf_, version, checksum) == 0)
    return;
  auto m = msg::createExtraMessageFromBuffer(version, this->buf_);
  if (m->hasAttr(msg::EXTRA_ATTR_U16::EXTRA_POWER_TOTAL))
    this->pub_sensor_(S_POWER_TOTAL, m->getAttr(msg::EXTRA_ATTR_U16::EXTRA_POWER_TOTAL));
  if (m->hasAttr(msg::EXTRA_ATTR_U16::EXTRA_VOLTAGE_GRID))
    this->pub_sensor_(S_VOLTAGE_GRID, m->getAttr(msg::EXTRA_ATTR_U16::EXTRA_VOLTAGE_GRID));
  if (m->hasAttr(msg::EXTRA_ATTR_U32::EXTRA_TOTAL_ENERGY))
    this->pub_sensor_(S_TOTAL_ENERGY, m->getAttr(msg::EXTRA_ATTR_U32::EXTRA_TOTAL_ENERGY));
  if (m->hasAttr(msg::EXTRA_ATTR_FLOAT::EXTRA_AMPERAGE))
    this->pub_sensor_(S_AMPERAGE, m->getAttr(msg::EXTRA_ATTR_FLOAT::EXTRA_AMPERAGE));
}

// ---------------------------------------------------------------------------------------------------------------------
// 74 - error history entry
// ---------------------------------------------------------------------------------------------------------------------

void AquaMQTTComponent::process_error_() {
  msg::ProtocolVersion version;
  msg::ProtocolChecksum checksum;
  if (this->proxy_.copy_frame(msg::ERROR_MESSAGE_IDENTIFIER, this->buf_, version, checksum) == 0)
    return;
  auto m = msg::createErrorMessageFromBuffer(version, this->buf_);
  if (m->isEmpty() || !m->hasAttr(msg::ERROR_ATTR_U8::ERROR_REQUEST_ID))
    return;

  using U8 = msg::ERROR_ATTR_U8;
  using U16 = msg::ERROR_ATTR_U16;
  using F = msg::ERROR_ATTR_FLOAT;
  std::string out;
  char tmp[48];
  snprintf(tmp, sizeof(tmp), "#%u", m->getAttr(U8::ERROR_REQUEST_ID));
  out += tmp;
  if (m->hasAttr(U8::ERROR_ERROR_CODE)) {
    snprintf(tmp, sizeof(tmp), " code %u", m->getAttr(U8::ERROR_ERROR_CODE));
    out += tmp;
  }
  if (m->hasAttr(U8::ERROR_DATE_DAY) && m->hasAttr(U8::ERROR_DATE_MONTH) && m->hasAttr(U16::ERROR_DATE_YEAR)) {
    snprintf(tmp, sizeof(tmp), " on %u.%u.%u", m->getAttr(U8::ERROR_DATE_DAY), m->getAttr(U8::ERROR_DATE_MONTH),
             m->getAttr(U16::ERROR_DATE_YEAR));
    out += tmp;
  }
  if (m->hasAttr(U8::ERROR_TIME_HOURS) && m->hasAttr(U8::ERROR_TIME_MINUTES)) {
    snprintf(tmp, sizeof(tmp), " %02u:%02u", m->getAttr(U8::ERROR_TIME_HOURS), m->getAttr(U8::ERROR_TIME_MINUTES));
    out += tmp;
  }
  struct FMap {
    F attr;
    const char *label;
  };
  static const FMap FLOATS[] = {
      {F::ERROR_WATER_TEMPERATURE, "water"},
      {F::ERROR_AIR_TEMPERATURE, "air"},
      {F::ERROR_EVAPORATOR_UPPER_TEMPERATURE, "evap upper"},
      {F::ERROR_EVAPORATOR_LOWER_TEMPERATURE, "evap lower"},
      {F::ERROR_COMPRESSOR_OUTLET_TEMPERATURE, "compressor"},
  };
  bool first = true;
  for (const auto &e : FLOATS) {
    if (!m->hasAttr(e.attr))
      continue;
    snprintf(tmp, sizeof(tmp), "%s%s %.1f°C", first ? " (" : ", ", e.label, m->getAttr(e.attr));
    out += tmp;
    first = false;
  }
  if (m->hasAttr(F::ERROR_FAN_SPEED_PWM)) {
    snprintf(tmp, sizeof(tmp), "%sfan %.0f%%", first ? " (" : ", ", m->getAttr(F::ERROR_FAN_SPEED_PWM));
    out += tmp;
    first = false;
  }
  if (!first)
    out += ")";

  ESP_LOGI(TAG, "Error history entry: %s", out.c_str());
  this->pub_text_(T_LAST_ERROR, out);
}

// ---------------------------------------------------------------------------------------------------------------------
// statistics / overrides
// ---------------------------------------------------------------------------------------------------------------------

void AquaMQTTComponent::publish_stats_() {
#ifdef USE_SENSOR
  static const msg::FrameBufferChannel CHANNELS[] = {msg::FrameBufferChannel::CH_LISTENER,
                                                     msg::FrameBufferChannel::CH_MAIN,
                                                     msg::FrameBufferChannel::CH_HMI};
  for (int c = 0; c < 3; c++) {
    const auto s = this->state_.get_statistics(CHANNELS[c]);
    const uint64_t values[5] = {s.msg_handled, s.msg_unhandled, s.msg_crc_fail, s.dropped_bytes, s.msg_sent};
    for (int v = 0; v < 5; v++)
      this->pub_sensor_(S_STATS_FIRST + c * 5 + v, static_cast<float>(values[v]));
  }
#endif
}

void AquaMQTTComponent::publish_overrides_() {
  if (!this->is_mitm()) {
    this->pub_text_(T_OVERRIDE_MODE, ::atlantic::mqtt::ENUM_AQUAMQTT_OVERRIDE_MODE_DEFAULT);
    this->pub_text_(T_ACTIVE_OVERRIDES, "none");
    return;
  }
  this->pub_text_(T_OVERRIDE_MODE, override_mode_str(this->proxy_.get_override_mode()));

  const auto o = this->proxy_.get_active_overrides();
  namespace mq = ::atlantic::mqtt;
  std::string out;
  auto add = [&out](bool active, const char *name) {
    if (!active)
      return;
    if (!out.empty())
      out += ", ";
    out += name;
  };
  add(o.operation_mode, mq::HMI_OPERATION_MODE);
  add(o.operation_type, mq::HMI_OPERATION_TYPE);
  add(o.water_temp_target, mq::HMI_HOT_WATER_TEMP_TARGET);
  add(o.heating_element_enabled, mq::HMI_HEATING_ELEMENT_ENABLED);
  add(o.emergency_mode_enabled, mq::HMI_EMERGENCY_MODE);
  add(o.installation_mode, mq::HMI_INSTALLATION_CONFIG);
  add(o.exhaust_fan_mode, mq::HMI_FAN_EXHAUST_CONFIG);
  add(o.airduct_config, mq::HMI_AIR_DUCT_CONFIG);
#ifdef USE_TIME
  add(this->time_ != nullptr && this->proxy_.is_override_time(), mq::HMI_TIME_AND_DATE);
#endif
  if (this->proxy_.is_pv_mode_heat_pump())
    add(true, mq::MAIN_STATE_SOLAR);
  if (this->proxy_.is_pv_mode_heat_element())
    add(true, mq::MAIN_STATE_PV);
  this->pub_text_(T_ACTIVE_OVERRIDES, out.empty() ? std::string("none") : out);
}

}  // namespace aquamqtt
}  // namespace esphome
