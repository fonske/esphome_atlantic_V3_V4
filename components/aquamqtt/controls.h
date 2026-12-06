#pragma once

// Control entities (MITM mode only). Each is guarded so the component builds when a platform is unused.

#include "esphome/core/component.h"
#include "esphome/core/helpers.h"

#include "aquamqtt.h"

#ifdef USE_SELECT
#include "esphome/components/select/select.h"
#endif
#ifdef USE_NUMBER
#include "esphome/components/number/number.h"
#endif
#ifdef USE_SWITCH
#include "esphome/components/switch/switch.h"
#endif
#ifdef USE_BUTTON
#include "esphome/components/button/button.h"
#endif
#ifdef USE_CLIMATE
#include "esphome/components/climate/climate.h"
#endif

namespace esphome {
namespace aquamqtt {

#ifdef USE_SELECT
// Keep in sync with SELECT_TYPES in select.py (option order matters!)
enum class SelectType : uint8_t { OPERATION_MODE, OPERATION_TYPE, INSTALLATION, FAN_EXHAUST, AIRDUCT };

class AquaSelect : public select::Select, public AquaListener, public Parented<AquaMQTTComponent> {
 public:
  void set_type(SelectType t) { this->type_ = t; }
  void on_hmi_update(const HmiSnapshot &hmi) override;

 protected:
  void control(size_t index) override;
  SelectType type_{SelectType::OPERATION_MODE};
};
#endif

#ifdef USE_NUMBER
class AquaTargetTemperatureNumber : public number::Number, public AquaListener, public Parented<AquaMQTTComponent> {
 public:
  void on_hmi_update(const HmiSnapshot &hmi) override;

 protected:
  void control(float value) override;
};
#endif

#ifdef USE_SWITCH
// Keep in sync with SWITCH_TYPES in switch.py
enum class SwitchType : uint8_t { HEATING_ELEMENT, EMERGENCY_MODE, PV_HEAT_PUMP, PV_HEAT_ELEMENT };

class AquaSwitch : public switch_::Switch, public Component, public AquaListener, public Parented<AquaMQTTComponent> {
 public:
  void set_type(SwitchType t) { this->type_ = t; }
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA - 1.0f; }
  void on_hmi_update(const HmiSnapshot &hmi) override;

 protected:
  void write_state(bool state) override;
  SwitchType type_{SwitchType::HEATING_ELEMENT};
  bool synced_{false};
};
#endif

#ifdef USE_BUTTON
class AquaResetOverridesButton : public button::Button, public Parented<AquaMQTTComponent> {
 protected:
  void press_action() override;
};
#endif

#ifdef USE_CLIMATE
/// Water heater as a climate entity, mapping like the upstream Home Assistant climate card:
///   mode OFF = MAN ECO OFF, AUTO = AUTO, HEAT = MAN ECO ON, preset BOOST = BOOST, preset AWAY = ABSENCE.
class AquaClimate : public climate::Climate, public AquaListener, public Parented<AquaMQTTComponent> {
 public:
  void on_hmi_update(const HmiSnapshot &hmi) override;
  void on_main_update(float water_temperature, bool heating) override;

 protected:
  climate::ClimateTraits traits() override;
  void control(const climate::ClimateCall &call) override;
};
#endif

}  // namespace aquamqtt
}  // namespace esphome
