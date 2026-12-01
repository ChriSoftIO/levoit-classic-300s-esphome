#pragma once

#include "esphome/core/defines.h"

#ifdef USE_BUTTON

#include "esphome/components/button/button.h"

#include "levoit_classic_300s.h"

namespace esphome {
namespace levoit_classic_300s {

enum ButtonType : uint8_t {
  RESET_MAINTENANCE,
  QUERY_STATUS,
};

class LevoitClassic300SButton : public button::Button {
 public:
  void set_parent(LevoitClassic300S *parent) { this->parent_ = parent; }
  void set_type(ButtonType type) { this->type_ = type; }

 protected:
  void press_action() override;

  LevoitClassic300S *parent_{nullptr};
  ButtonType type_{ButtonType::QUERY_STATUS};
};

}  // namespace levoit_classic_300s
}  // namespace esphome

#endif  // USE_BUTTON

