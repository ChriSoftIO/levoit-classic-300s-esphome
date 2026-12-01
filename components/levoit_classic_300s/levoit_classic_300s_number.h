#pragma once

#include "esphome/core/defines.h"

#ifdef USE_NUMBER

#include "esphome/components/number/number.h"
#include "esphome/core/component.h"

#include "levoit_classic_300s.h"

namespace esphome {
namespace levoit_classic_300s {

enum NumberType : uint8_t {
  TARGET_HUMIDITY,
  TIMER_MINUTES,
};

class LevoitClassic300SNumber : public number::Number, public Component {
 public:
  void set_parent(LevoitClassic300S *parent) { this->parent_ = parent; }
  void set_type(NumberType type) { this->type_ = type; }

  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

 protected:
  void control(float value) override;
  void update_state_();

  LevoitClassic300S *parent_{nullptr};
  NumberType type_{NumberType::TARGET_HUMIDITY};
};

}  // namespace levoit_classic_300s
}  // namespace esphome

#endif  // USE_NUMBER

