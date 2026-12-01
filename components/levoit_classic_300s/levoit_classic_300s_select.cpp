#include "esphome/core/defines.h"

#ifdef USE_SELECT

#include "levoit_classic_300s_select.h"

#include "esphome/core/log.h"

namespace esphome {
namespace levoit_classic_300s {

static const char *const SELECT_TAG = "levoit_classic_300s.select";

void LevoitClassic300SSelect::setup() {
  if (this->parent_ == nullptr) {
    ESP_LOGE(SELECT_TAG, "Hub pointer is null");
    return;
  }
  this->parent_->add_on_status_callback([this]() { this->update_state_(); });
}

void LevoitClassic300SSelect::dump_config() {
  const char *type = "unknown";
  switch (this->type_) {
    case SelectType::MODE:
      type = "mode";
      break;
    case SelectType::MIST_LEVEL:
      type = "mist_level";
      break;
  }
  ESP_LOGCONFIG(SELECT_TAG, "Levoit Classic 300S select: type=%s", type);
}

void LevoitClassic300SSelect::control(size_t index) {
  if (this->parent_ == nullptr) {
    return;
  }

  switch (this->type_) {
    case SelectType::MODE: {
      if (index == 0) {
        this->parent_->set_mode(WorkMode::AUTO, this->parent_->auto_target());
      } else if (index == 1) {
        this->parent_->set_mode(WorkMode::MANUAL, this->parent_->manual_level());
      } else if (index == 2) {
        this->parent_->set_mode(WorkMode::SLEEP, this->parent_->sleep_target());
      } else {
        ESP_LOGW(SELECT_TAG, "Invalid mode index %u", static_cast<unsigned>(index));
        return;
      }
      break;
    }

    case SelectType::MIST_LEVEL: {
      if (index >= 9) {
        ESP_LOGW(SELECT_TAG, "Invalid mist level index %u", static_cast<unsigned>(index));
        return;
      }
      this->parent_->set_manual_level(static_cast<uint8_t>(index + 1));
      break;
    }
  }

  // Optimistic publish; the authoritative value arrives in the next status.
  this->publish_state(index);
}

void LevoitClassic300SSelect::update_state_() {
  if (this->parent_ == nullptr) {
    return;
  }

  switch (this->type_) {
    case SelectType::MODE: {
      switch (this->parent_->work_mode()) {
        case WorkMode::AUTO:
          this->publish_state(static_cast<size_t>(0));
          break;
        case WorkMode::MANUAL:
          this->publish_state(static_cast<size_t>(1));
          break;
        case WorkMode::SLEEP:
          this->publish_state(static_cast<size_t>(2));
          break;
        default:
          break;
      }
      break;
    }

    case SelectType::MIST_LEVEL: {
      const uint8_t level = this->parent_->manual_level();
      if (level >= 1 && level <= 9) {
        this->publish_state(static_cast<size_t>(level - 1));
      }
      break;
    }
  }
}

}  // namespace levoit_classic_300s
}  // namespace esphome

#endif  // USE_SELECT

