#pragma once

#include "esphome/core/defines.h"

#ifdef USE_SWITCH

#include "esphome/components/switch/switch.h"
#include "esphome/core/component.h"

#include "levoit_classic_300s.h"

namespace esphome {
namespace levoit_classic_300s {

enum SwitchType : uint8_t {
  POWER,
  DISPLAY,
  STOP_AT_TARGET,
};

class LevoitClassic300SSwitch : public switch_::Switch, public Component {
 public:
  void set_parent(LevoitClassic300S *parent) { this->parent_ = parent; }
  void set_type(SwitchType type) { this->type_ = type; }

  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

 protected:
  void write_state(bool state) override;
  void update_state_();

  LevoitClassic300S *parent_{nullptr};
  SwitchType type_{SwitchType::POWER};
};

}  // namespace levoit_classic_300s
}  // namespace esphome

#endif  // USE_SWITCH

