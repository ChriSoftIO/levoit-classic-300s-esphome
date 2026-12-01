#include "esphome/core/defines.h"

#ifdef USE_BUTTON

#include "levoit_classic_300s_button.h"

#include "esphome/core/log.h"

namespace esphome {
namespace levoit_classic_300s {

static const char *const BUTTON_TAG = "levoit_classic_300s.button";

void LevoitClassic300SButton::press_action() {
  if (this->parent_ == nullptr) {
    return;
  }
  switch (this->type_) {
    case ButtonType::RESET_MAINTENANCE:
      this->parent_->reset_maintenance_counter();
      break;
    case ButtonType::QUERY_STATUS:
      this->parent_->request_status();
      break;
  }
}

}  // namespace levoit_classic_300s
}  // namespace esphome

#endif  // USE_BUTTON

