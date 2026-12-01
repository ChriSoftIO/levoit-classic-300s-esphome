#include "esphome/core/defines.h"

#ifdef USE_SWITCH

#include "levoit_classic_300s_switch.h"

#include "esphome/core/log.h"

namespace esphome {
namespace levoit_classic_300s {

static const char *const SWITCH_TAG = "levoit_classic_300s.switch";

void LevoitClassic300SSwitch::setup() {
  if (this->parent_ == nullptr) {
    ESP_LOGE(SWITCH_TAG, "Hub pointer is null");
    return;
  }
  this->parent_->add_on_status_callback([this]() { this->update_state_(); });
}

void LevoitClassic300SSwitch::dump_config() {
  const char *type = "unknown";
  switch (this->type_) {
    case SwitchType::POWER:
      type = "power";
      break;
    case SwitchType::DISPLAY:
      type = "display";
      break;
    case SwitchType::STOP_AT_TARGET:
      type = "stop_at_target";
      break;
  }
  ESP_LOGCONFIG(SWITCH_TAG, "Levoit Classic 300S switch: type=%s", type);
}

void LevoitClassic300SSwitch::write_state(bool state) {
  if (this->parent_ == nullptr) {
    return;
  }
  switch (this->type_) {
    case SwitchType::POWER:
      this->parent_->set_power(state);
      break;
    case SwitchType::DISPLAY:
      this->parent_->set_display(state);
      break;
    case SwitchType::STOP_AT_TARGET:
      this->parent_->set_stop_at_target(state);
      break;
  }
  // The authoritative state comes back in the next status frame; publish
  // optimistically so the UI does not stay stuck while waiting for the MCU.
  this->publish_state(state);
}

void LevoitClassic300SSwitch::update_state_() {
  if (this->parent_ == nullptr) {
    return;
  }
  switch (this->type_) {
    case SwitchType::POWER:
      this->publish_state(this->parent_->power_state());
      break;
    case SwitchType::DISPLAY:
      this->publish_state(this->parent_->display_state());
      break;
    case SwitchType::STOP_AT_TARGET:
      this->publish_state(this->parent_->stop_at_target_state());
      break;
  }
}

}  // namespace levoit_classic_300s
}  // namespace esphome

#endif  // USE_SWITCH

