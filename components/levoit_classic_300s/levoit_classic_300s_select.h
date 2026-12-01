#pragma once

#include "esphome/core/defines.h"

#ifdef USE_SELECT

#include "esphome/components/select/select.h"
#include "esphome/core/component.h"

#include "levoit_classic_300s.h"

namespace esphome {
namespace levoit_classic_300s {

enum SelectType : uint8_t {
  MODE,
  MIST_LEVEL,
  NIGHT_LIGHT_MODE,
};

class LevoitClassic300SSelect : public select::Select, public Component {
 public:
  void set_parent(LevoitClassic300S *parent) { this->parent_ = parent; }
  void set_type(SelectType type) { this->type_ = type; }

  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

 protected:
  void control(size_t index) override;
  void update_state_();

  LevoitClassic300S *parent_{nullptr};
  SelectType type_{SelectType::MODE};
};

}  // namespace levoit_classic_300s
}  // namespace esphome

#endif  // USE_SELECT

