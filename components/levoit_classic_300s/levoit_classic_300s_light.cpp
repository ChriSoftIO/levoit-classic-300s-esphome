#include "esphome/core/defines.h"

#ifdef USE_LIGHT

#include "levoit_classic_300s_light.h"

#include "esphome/core/log.h"

#include <cmath>

namespace esphome {
namespace levoit_classic_300s {

static const char *const LIGHT_TAG = "levoit_classic_300s.light";

void LevoitClassic300SLight::setup() {
  if (this->parent_ == nullptr) {
    ESP_LOGE(LIGHT_TAG, "Hub pointer is null");
    return;
  }
  this->parent_->add_on_status_callback([this]() { this->update_state_(); });
}

void LevoitClassic300SLight::dump_config() {
  ESP_LOGCONFIG(LIGHT_TAG, "Levoit Classic 300S night light (brightness only)");
}

light::LightTraits LevoitClassic300SLight::get_traits() {
  light::LightTraits traits;
  traits.set_supported_color_modes({light::ColorMode::BRIGHTNESS});
  return traits;
}

void LevoitClassic300SLight::write_state(light::LightState *state) {
  if (this->parent_ == nullptr) {
    return;
  }

  // Use the target (remote) values, not the intermediate values of a transition:
  // the MCU only needs the final brightness, and sending every transition step
  // would flood the 9600 baud link.
  float brightness = state->remote_values.get_brightness();
  if (!state->remote_values.is_on()) {
    brightness = 0.0f;
  }

  const uint8_t percent = static_cast<uint8_t>(std::lround(brightness * 100.0f));
  if (this->last_sent_percent_ == static_cast<int>(percent)) {
    return;
  }
  this->last_sent_percent_ = static_cast<int>(percent);
  this->parent_->set_night_light(percent);
}

void LevoitClassic300SLight::update_state_() {
  if (this->parent_ == nullptr || this->state_ == nullptr) {
    return;
  }

  light::LightColorValues values = this->state_->current_values;
  const uint8_t level = this->parent_->night_light_level();

  if (level == 0) {
    values.set_state(false);
    values.set_brightness(0.0f);
  } else {
    values.set_state(true);
    values.set_brightness(static_cast<float>(level) / 100.0f);
  }

  // Reflect the MCU state without treating it as a user write.
  this->state_->set_external_state(values);
  // Remember what the MCU already reports so a later user write to the same
  // level does not echo a redundant command.
  this->last_sent_percent_ = static_cast<int>(level);
}

}  // namespace levoit_classic_300s
}  // namespace esphome

#endif  // USE_LIGHT

