#include "esphome/core/defines.h"

#ifdef USE_NUMBER

#include "levoit_classic_300s_number.h"

#include "esphome/core/log.h"

#include <cmath>

namespace esphome {
namespace levoit_classic_300s {

static const char *const NUMBER_TAG = "levoit_classic_300s.number";

void LevoitClassic300SNumber::setup() {
  if (this->parent_ == nullptr) {
    ESP_LOGE(NUMBER_TAG, "Hub pointer is null");
    return;
  }
  this->parent_->add_on_status_callback([this]() { this->update_state_(); });
}

void LevoitClassic300SNumber::dump_config() {
  const char *type = "unknown";
  switch (this->type_) {
    case NumberType::TARGET_HUMIDITY:
      type = "target_humidity";
      break;
    case NumberType::TIMER_MINUTES:
      type = "timer_minutes";
      break;
  }
  ESP_LOGCONFIG(NUMBER_TAG, "Levoit Classic 300S number: type=%s", type);
}

void LevoitClassic300SNumber::control(float value) {
  if (this->parent_ == nullptr) {
    return;
  }

  const int rounded = static_cast<int>(std::lround(value));

  switch (this->type_) {
    case NumberType::TARGET_HUMIDITY: {
      int target = rounded;
      if (target < 30) {
        target = 30;
      } else if (target > 80) {
        target = 80;
      }
      const bool accepted = this->parent_->set_target_humidity(static_cast<uint8_t>(target));
      this->publish_state(accepted ? static_cast<float>(target)
                                   : static_cast<float>(this->parent_->target_humidity()));
      break;
    }

    case NumberType::TIMER_MINUTES:
      if (rounded < 0) {
        this->publish_state(0.0f);
        this->parent_->set_timer_minutes(0);
      } else if (rounded > 720) {
        this->publish_state(720.0f);
        this->parent_->set_timer_minutes(720);
      } else {
        this->publish_state(static_cast<float>(rounded));
        this->parent_->set_timer_minutes(static_cast<uint16_t>(rounded));
      }
      break;
  }
}

void LevoitClassic300SNumber::update_state_() {
  if (this->parent_ == nullptr) {
    return;
  }
  switch (this->type_) {
    case NumberType::TARGET_HUMIDITY:
      this->publish_state(static_cast<float>(this->parent_->target_humidity()));
      break;
    case NumberType::TIMER_MINUTES:
      this->publish_state(static_cast<float>(this->parent_->timer_minutes()));
      break;
  }
}

}  // namespace levoit_classic_300s
}  // namespace esphome

#endif  // USE_NUMBER

