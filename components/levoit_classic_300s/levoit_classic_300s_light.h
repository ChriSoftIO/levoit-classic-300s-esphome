#pragma once

#include "esphome/core/defines.h"

#ifdef USE_LIGHT

#include "esphome/components/light/light_output.h"
#include "esphome/components/light/light_state.h"
#include "esphome/core/component.h"

#include "levoit_classic_300s.h"

namespace esphome {
namespace levoit_classic_300s {

class LevoitClassic300SLight : public light::LightOutput, public Component {
 public:
  void set_parent(LevoitClassic300S *parent) { this->parent_ = parent; }
  void set_state(light::LightState *state) { this->state_ = state; }

  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  light::LightTraits get_traits() override;
  void write_state(light::LightState *state) override;

 protected:
  void update_state_();

  LevoitClassic300S *parent_{nullptr};
  light::LightState *state_{nullptr};
  int last_sent_percent_{-1};
};

}  // namespace levoit_classic_300s
}  // namespace esphome

#endif  // USE_LIGHT

