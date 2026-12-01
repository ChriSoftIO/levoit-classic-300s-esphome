#include "levoit_classic_300s.h"
#include "a5_protocol.h"

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstring>

namespace esphome {
namespace levoit_classic_300s {

ESPHOME_LOG_TAG(TAG, "levoit_classic_300s");

// A5 protocol constants.
static constexpr uint8_t A5_MAGIC = a5::MAGIC;
static constexpr uint8_t A5_TYPE_COMMAND = a5::TYPE_COMMAND;
static constexpr uint8_t A5_TYPE_REPLY = a5::TYPE_REPLY;
static constexpr uint8_t A5_TYPE_NACK = a5::TYPE_NACK;
static constexpr uint8_t A5_TYPE_STATUS = a5::TYPE_STATUS;
static constexpr size_t A5_HEADER_LEN = a5::HEADER_LEN;
static constexpr uint16_t A5_MAX_PAYLOAD = a5::MAX_PAYLOAD;

// Command codes (verified against the Vesync-RTOS v3.0-831 disassembly and
// the public A5 protocol description).
static constexpr uint16_t CMD_POWER = 0xA000;
static constexpr uint16_t CMD_TARGET_HUMIDITY = 0xA2E8;
static constexpr uint16_t CMD_NIGHT_LIGHT = 0xA003;
static constexpr uint16_t CMD_DISPLAY = 0xA105;
static constexpr uint16_t CMD_MANUAL_MODE = 0xA260;
static constexpr uint16_t CMD_STOP_AT_TARGET = 0xA5E5;
static constexpr uint16_t CMD_TIMER_LOGO = 0xA26A;
static constexpr uint16_t CMD_AUTO_MODE = 0x4080;
static constexpr uint16_t CMD_SLEEP_MODE = 0x4082;
static constexpr uint16_t CMD_QUERY_STATUS = 0x4084;
static constexpr uint16_t CMD_SYNC_PREAMBLE = 0xA129;
static constexpr uint16_t CMD_PRODUCTION_RESULT = 0xD004;
static constexpr uint16_t CMD_PRODUCTION_PROGRESS = 0xD005;
static constexpr uint16_t CMD_REBOOT_MCU = 0xD007;
static constexpr uint16_t CMD_UART_TEST = 0xD101;

// Short MCU event codes (A5-02 len=5).
static constexpr uint8_t EVENT_BUTTON_5S = 0x02;
static constexpr uint8_t EVENT_BUTTON_5S_RELEASE = 0x03;
static constexpr uint8_t EVENT_BUTTON_15S = 0x04;

void LevoitClassic300S::setup() {
  ESP_LOGI(TAG, "Levoit Classic 300S component v%s", COMPONENT_VERSION);

  this->run_hours_pref_ = global_preferences->make_preference<float>(0x4C65766F);
  if (this->run_hours_pref_.load(&this->run_hours_)) {
    ESP_LOGI(TAG, "Restored runtime counter: %.2f h", this->run_hours_);
  } else {
    this->run_hours_ = 0.0f;
  }

  if (this->component_version_text_sensor_ != nullptr) {
    this->component_version_text_sensor_->publish_state(COMPONENT_VERSION);
  }

  this->last_run_tick_ms_ = millis();
  this->last_comm_check_ms_ = millis();

  if (this->passive_mode_) {
    ESP_LOGW(TAG, "Passive monitor mode enabled: no frames will be transmitted");
    if (this->comm_state_text_sensor_ != nullptr) {
      this->comm_state_text_sensor_->publish_state(this->comm_state_to_str_(CommState::PASSIVE));
    }
    if (this->comm_ok_binary_sensor_ != nullptr) {
      this->comm_ok_binary_sensor_->publish_state(false);
    }
    return;
  }

  // Startup sequence documented for replacement firmware:
  // 1. timer icon OFF, 2. request full status.
  this->set_timer_logo(false);
  this->request_status();
  this->last_status_request_ms_ = millis();
}

void LevoitClassic300S::loop() {
  // Only read when bytes are actually buffered: UARTComponent::read_byte() waits
  // up to 100 ms for a byte if none is available, which would block the loop.
  while (this->available() > 0) {
    uint8_t byte;
    if (!this->read_byte(&byte)) {
      break;
    }
    this->handle_incoming_byte_(byte);
  }

  // A frame that stops mid-way is a broken/incomplete transmission.
  if (this->parser_state_ != ParserState::MAGIC &&
      (millis() - this->last_rx_byte_ms_) > 100) {
    this->rx_timeouts_++;
    ESP_LOGW(TAG, "Incomplete A5 frame timed out (state=%u)", static_cast<unsigned>(this->parser_state_));
    this->reset_parser_();
  }

  if (!this->passive_mode_) {
    if ((millis() - this->last_status_request_ms_) >= this->status_interval_ms_) {
      this->request_status();
      this->last_status_request_ms_ = millis();
    }
    this->retry_pending_();
    this->send_next_queued_();
  }

  this->update_comm_state_();
  this->check_timer_();
  this->update_run_hours_();

  static uint32_t last_diag_ms = 0;
  if ((millis() - last_diag_ms) >= 60000) {
    last_diag_ms = millis();
    this->publish_diagnostics_();
  }
}

void LevoitClassic300S::dump_config() {
  ESP_LOGCONFIG(TAG, "Levoit Classic 300S:");
  ESP_LOGCONFIG(TAG, "  Component version: %s", COMPONENT_VERSION);
  ESP_LOGCONFIG(TAG, "  Passive mode: %s", YESNO(this->passive_mode_));
  ESP_LOGCONFIG(TAG, "  Status interval: %" PRIu32 " ms", this->status_interval_ms_);
  ESP_LOGCONFIG(TAG, "  Status timeout: %" PRIu32 " ms", this->status_timeout_ms_);
  ESP_LOGCONFIG(TAG, "  Command timeout: %" PRIu32 " ms", this->command_timeout_ms_);
  ESP_LOGCONFIG(TAG, "  Max retries: %u", static_cast<unsigned>(this->max_retries_));
  ESP_LOGCONFIG(TAG, "  Fail-safe on link loss: %s", YESNO(this->fail_safe_));
  ESP_LOGCONFIG(TAG, "  Block power-on with water empty/tank removed: %s", YESNO(this->block_on_water_empty_));
  ESP_LOGCONFIG(TAG, "  Block mist commands without water: %s", YESNO(this->block_mist_without_water_));
  ESP_LOGCONFIG(TAG, "  Runtime counter: %.2f h", this->run_hours_);
  ESP_LOGCONFIG(TAG, "  Last RX frame: %s", this->last_rx_frame_.c_str());
  ESP_LOGCONFIG(TAG, "  Last TX frame: %s", this->last_tx_frame_.c_str());
}

// ---------------------------------------------------------------------------
// Receive path
// ---------------------------------------------------------------------------

void LevoitClassic300S::reset_parser_() {
  this->parser_state_ = ParserState::MAGIC;
  this->rx_frame_.clear();
  this->rx_expected_len_ = 0;
  this->rx_payload_index_ = 0;
}

void LevoitClassic300S::handle_incoming_byte_(uint8_t byte) {
  this->last_rx_byte_ms_ = millis();

  switch (this->parser_state_) {
    case ParserState::MAGIC:
      if (byte == A5_MAGIC) {
        this->rx_frame_.clear();
        this->rx_frame_.push_back(byte);
        this->parser_state_ = ParserState::TYPE;
      }
      break;

    case ParserState::TYPE:
      this->rx_frame_.push_back(byte);
      this->parser_state_ = ParserState::ID;
      break;

    case ParserState::ID:
      this->rx_frame_.push_back(byte);
      this->parser_state_ = ParserState::LEN_LO;
      break;

    case ParserState::LEN_LO:
      this->rx_frame_.push_back(byte);
      this->parser_state_ = ParserState::LEN_HI;
      break;

    case ParserState::LEN_HI: {
      this->rx_frame_.push_back(byte);
      const uint16_t len = static_cast<uint16_t>(this->rx_frame_[3]) |
                           (static_cast<uint16_t>(this->rx_frame_[4]) << 8);
      if (len > A5_MAX_PAYLOAD) {
        ESP_LOGW(TAG, "A5 payload too large (%u), dropping frame", static_cast<unsigned>(len));
        this->unknown_frames_++;
        this->reset_parser_();
        break;
      }
      this->rx_expected_len_ = len;
      this->parser_state_ = ParserState::CHECKSUM;
      break;
    }

    case ParserState::CHECKSUM:
      this->rx_frame_.push_back(byte);
      this->rx_payload_index_ = 0;
      if (this->rx_expected_len_ == 0) {
        this->handle_frame_(this->rx_frame_);
        this->reset_parser_();
      } else {
        this->parser_state_ = ParserState::PAYLOAD;
      }
      break;

    case ParserState::PAYLOAD:
      this->rx_frame_.push_back(byte);
      this->rx_payload_index_++;
      if (this->rx_payload_index_ >= this->rx_expected_len_) {
        this->handle_frame_(this->rx_frame_);
        this->reset_parser_();
      }
      break;
  }
}

void LevoitClassic300S::handle_frame_(const std::vector<uint8_t> &frame) {
  if (frame.size() < A5_HEADER_LEN) {
    this->unknown_frames_++;
    return;
  }

  // Checksum: sum of every byte, including the checksum, must be 0xFF.
  if (!a5::validate_frame(frame.data(), frame.size())) {
    this->checksum_errors_++;
    const uint8_t expected = a5::compute_checksum(frame.data(), frame.size() - 1);
    ESP_LOGW(TAG, "A5 checksum/length error: expected 0x%02X got 0x%02X, frame=%s",
             static_cast<unsigned>(expected), static_cast<unsigned>(frame[5]),
             this->frame_to_hex_(frame.data(), frame.size()).c_str());
    return;
  }

  this->rx_frames_++;
  this->last_rx_frame_ = this->frame_to_hex_(frame.data(), frame.size());

  const uint8_t type = frame[1];
  const uint8_t packet_id = frame[2];
  const uint16_t payload_len = static_cast<uint16_t>(frame[3]) |
                               (static_cast<uint16_t>(frame[4]) << 8);
  const uint8_t *payload = frame.data() + A5_HEADER_LEN;

  if (this->debug_frames_) {
    ESP_LOGD(TAG, "RX type=0x%02X id=%u len=%u frame=%s", static_cast<unsigned>(type),
             static_cast<unsigned>(packet_id), static_cast<unsigned>(payload_len),
             this->last_rx_frame_.c_str());
  }

  switch (type) {
    case A5_TYPE_REPLY:
      if (payload_len == 4) {
        // Short ACK: 01 xx yy 00, where xx yy is the command code.
        const uint16_t command = static_cast<uint16_t>(payload[1]) |
                                 (static_cast<uint16_t>(payload[2]) << 8);
        if (this->pending_ && packet_id == this->pending_packet_id_) {
          ESP_LOGD(TAG, "ACK for %s (0x%04X), id=%u", this->command_to_str_(command),
                   static_cast<unsigned>(command), static_cast<unsigned>(packet_id));
          this->clear_pending_();
        } else {
          ESP_LOGD(TAG, "Unsolicited ACK for %s (0x%04X), id=%u",
                   this->command_to_str_(command), static_cast<unsigned>(command),
                   static_cast<unsigned>(packet_id));
        }
      } else if (payload_len == 20) {
        this->handle_status_payload_(payload, payload_len);
      } else {
        this->unknown_frames_++;
        ESP_LOGW(TAG, "Unknown A5-12 payload length %u", static_cast<unsigned>(payload_len));
      }
      break;

    case A5_TYPE_NACK:
      if (payload_len >= 4) {
        this->last_nack_code_ = payload[3];
        this->nacks_++;
        if (this->pending_ && packet_id == this->pending_packet_id_) {
          ESP_LOGW(TAG, "NACK for %s (0x%04X), code=0x%02X", this->command_to_str_(this->pending_command_),
                   static_cast<unsigned>(this->pending_command_), static_cast<unsigned>(payload[3]));
          bool state_reverted = false;
          if (this->pending_command_ == CMD_POWER) {
            this->power_state_ = this->reported_power_state_;
            state_reverted = true;
          }
          if (this->pending_command_ == CMD_TARGET_HUMIDITY ||
              this->pending_command_ == CMD_AUTO_MODE ||
              this->pending_command_ == CMD_SLEEP_MODE) {
            // The MCU rejected the target change: restore the last reported
            // target so the number entity does not keep an optimistic value.
            this->target_humidity_ = this->reported_target_humidity_;
            this->desired_target_humidity_ = this->reported_target_humidity_;
            this->desired_target_set_ = false;
            state_reverted = true;
          }
          if (this->pending_command_ == CMD_AUTO_MODE ||
              this->pending_command_ == CMD_SLEEP_MODE ||
              this->pending_command_ == CMD_MANUAL_MODE) {
            this->work_mode_ = this->reported_work_mode_;
            state_reverted = true;
          }
          if (state_reverted) {
            this->status_callback_.call();
          }
          this->clear_pending_();
        } else {
          ESP_LOGW(TAG, "Unsolicited NACK, code=0x%02X", static_cast<unsigned>(payload[3]));
        }
      } else {
        this->unknown_frames_++;
      }
      break;

    case A5_TYPE_STATUS:
      if (payload_len == 20) {
        this->handle_status_payload_(payload, payload_len);
      } else if (payload_len == 5) {
        this->handle_short_event_(payload, payload_len);
      } else {
        this->unknown_frames_++;
        ESP_LOGW(TAG, "Unknown A5-02 payload length %u", static_cast<unsigned>(payload_len));
      }
      break;

    default:
      this->unknown_frames_++;
      ESP_LOGW(TAG, "Unknown A5 frame type 0x%02X", static_cast<unsigned>(type));
      break;
  }
}

void LevoitClassic300S::handle_status_payload_(const uint8_t *p, size_t len) {
  if (len != 20) {
    this->unknown_frames_++;
    return;
  }

  // The first bytes are a fixed status object header.  Do not reject a frame
  // because of them: the MCU uses 0x84 in the reply to a 0x84 request and
  // 0x85 in spontaneous status frames.
  const bool first_status = !this->got_first_status_;

  this->power_state_ = p[7] != 0;
  this->reported_power_state_ = this->power_state_;
  this->tank_removed_ = p[8] != 0;
  this->water_empty_ = p[9] != 0;
  this->target_stop_active_ = p[10] != 0;
  this->display_state_ = p[11] != 0;
  this->mist_active_ = p[12] != 0;
  this->target_humidity_ = p[13];
  this->reported_target_humidity_ = p[13];
  if (!this->desired_target_set_) {
    this->desired_target_humidity_ = p[13];
    this->desired_target_set_ = true;
  }
  this->current_humidity_ = p[14];
  this->temperature_c_ = static_cast<int8_t>(p[15]);
  this->output_level_ = p[17];
  this->night_light_level_ = p[18];
  this->error_code_ = p[19];

  switch (p[16]) {
    case 0x00:
      this->work_mode_ = WorkMode::AUTO;
      break;
    case 0x01:
      this->work_mode_ = WorkMode::MANUAL;
      break;
    case 0x02:
      this->work_mode_ = WorkMode::SLEEP;
      break;
    default:
      this->work_mode_ = WorkMode::UNKNOWN;
      break;
  }
  this->reported_work_mode_ = this->work_mode_;

  // Keep the per-mode target in sync with what the appliance reports.
  if (this->work_mode_ == WorkMode::AUTO) {
    this->auto_target_ = this->target_humidity_;
  } else if (this->work_mode_ == WorkMode::SLEEP) {
    this->sleep_target_ = this->target_humidity_;
  } else if (this->work_mode_ == WorkMode::MANUAL) {
    if (this->output_level_ >= 1 && this->output_level_ <= 9) {
      this->manual_level_ = this->output_level_;
    }
  }

  this->got_first_status_ = true;
  this->last_status_ms_ = millis();
  this->comm_ok_ = true;
  this->fail_safe_sent_ = false;

  // A full status frame is the reply to a query_status command; the MCU does
  // not send a separate short ACK for 0x4084.
  if (this->pending_ && this->pending_command_ == CMD_QUERY_STATUS) {
    this->clear_pending_();
  }

  if (first_status) {
    ESP_LOGI(TAG, "First status: power=%s mode=%s humidity=%u%% target=%u%% temp=%d C water_empty=%s tank_removed=%s",
             YESNO(this->power_state_), this->mode_to_str_(this->work_mode_),
             static_cast<unsigned>(this->current_humidity_), static_cast<unsigned>(this->target_humidity_),
             static_cast<int>(this->temperature_c_), YESNO(this->water_empty_), YESNO(this->tank_removed_));
  }

  this->publish_status_();
}

void LevoitClassic300S::handle_short_event_(const uint8_t *p, size_t len) {
  if (len != 5 || p[0] != 0x01 || p[2] != 0xD1 || p[3] != 0x00) {
    this->unknown_frames_++;
    ESP_LOGW(TAG, "Unknown short event: %s", this->frame_to_hex_(p, len).c_str());
    return;
  }

  ESP_LOGD(TAG, "Short MCU event: button=%u event=%u", static_cast<unsigned>(p[1]),
           static_cast<unsigned>(p[4]));

  if (p[1] == 0x02 && p[4] == EVENT_BUTTON_5S) {
    ESP_LOGI(TAG, "Physical power button held ~5 s (Wi-Fi pairing/reconnect threshold)");
    this->power_hold_5s_trigger_.trigger();
  } else if (p[1] == 0x02 && p[4] == EVENT_BUTTON_5S_RELEASE) {
    ESP_LOGI(TAG, "Physical power button released after ~5 s");
  } else if (p[1] == 0x03 && p[4] == EVENT_BUTTON_15S) {
    ESP_LOGI(TAG, "Physical power button held ~15 s (factory-reset threshold)");
    this->power_hold_15s_trigger_.trigger();
  }
}

// ---------------------------------------------------------------------------
// Transmit path
// ---------------------------------------------------------------------------

void LevoitClassic300S::write_frame_(const uint8_t *payload, size_t len, uint8_t packet_id) {
  if (len > A5_MAX_PAYLOAD) {
    ESP_LOGE(TAG, "Refusing to send oversized payload (%u bytes)", static_cast<unsigned>(len));
    return;
  }

  uint8_t frame[A5_HEADER_LEN + A5_MAX_PAYLOAD];
  const size_t frame_len = a5::build_frame(frame, sizeof(frame), A5_TYPE_COMMAND, packet_id, payload, len);
  if (frame_len == 0) {
    ESP_LOGE(TAG, "Could not build A5 frame (payload length %u)", static_cast<unsigned>(len));
    return;
  }

  this->write_array(frame, frame_len);
  this->tx_frames_++;
  this->last_tx_frame_ = this->frame_to_hex_(frame, frame_len);

  if (this->debug_frames_) {
    ESP_LOGD(TAG, "TX id=%u len=%u frame=%s", static_cast<unsigned>(packet_id),
             static_cast<unsigned>(len), this->last_tx_frame_.c_str());
  }
}

void LevoitClassic300S::send_payload_(const uint8_t *payload, size_t len) {
  if (this->passive_mode_) {
    ESP_LOGW(TAG, "Passive mode: refusing to transmit");
    return;
  }

  const uint8_t packet_id = this->next_packet_id_++;
  this->write_frame_(payload, len, packet_id);

  this->pending_ = true;
  this->pending_packet_id_ = packet_id;
  this->pending_command_ = this->command_from_payload_(payload, len);
  this->pending_payload_.assign(payload, payload + len);
  this->pending_since_ms_ = millis();
  this->retry_count_ = 0;
}

void LevoitClassic300S::send_command_(uint16_t command, const uint8_t *data, size_t len) {
  if (this->passive_mode_) {
    ESP_LOGW(TAG, "Passive mode: refusing to queue command 0x%04X", static_cast<unsigned>(command));
    return;
  }
  if (len > MAX_COMMAND_DATA) {
    ESP_LOGE(TAG, "Command 0x%04X has too much data (%u bytes)", static_cast<unsigned>(command),
             static_cast<unsigned>(len));
    return;
  }

  // Do not touch the appliance before we have seen a full status frame: at
  // boot the cached water/tank state is unknown, so an actuator command could
  // be unsafe.  Query, timer-icon and sync commands are read-only/safe, and a
  // power-off is always allowed.
  const bool is_power_off = (command == CMD_POWER && data != nullptr && len >= 1 && data[0] == 0x00);
  const bool is_safe_command = (command == CMD_QUERY_STATUS || command == CMD_TIMER_LOGO ||
                                command == CMD_SYNC_PREAMBLE || is_power_off);
  if (!this->got_first_status_ && !is_safe_command) {
    ESP_LOGW(TAG, "Ignoring command 0x%04X (%s) before the first status frame",
             static_cast<unsigned>(command), this->command_to_str_(command));
    return;
  }

  if (this->queue_count_ >= COMMAND_QUEUE_SIZE) {
    ESP_LOGW(TAG, "Command queue full; dropping 0x%04X (%s)", static_cast<unsigned>(command),
             this->command_to_str_(command));
    return;
  }

  QueuedCommand &queued = this->command_queue_[this->queue_tail_];
  queued.command = command;
  queued.len = 0;
  queued.payload[queued.len++] = 0x01;  // A5 transport-layer type used by the stock firmware
  queued.payload[queued.len++] = static_cast<uint8_t>(command & 0xFF);
  queued.payload[queued.len++] = static_cast<uint8_t>((command >> 8) & 0xFF);
  queued.payload[queued.len++] = 0x00;  // fixed header byte
  if (data != nullptr && len > 0) {
    std::memcpy(queued.payload + queued.len, data, len);
    queued.len += static_cast<uint8_t>(len);
  }

  this->queue_tail_ = static_cast<uint8_t>((this->queue_tail_ + 1) % COMMAND_QUEUE_SIZE);
  this->queue_count_++;
}

bool LevoitClassic300S::queue_contains_(uint16_t command) const {
  for (uint8_t i = 0; i < this->queue_count_; i++) {
    const uint8_t index = static_cast<uint8_t>((this->queue_head_ + i) % COMMAND_QUEUE_SIZE);
    if (this->command_queue_[index].command == command) {
      return true;
    }
  }
  return false;
}

void LevoitClassic300S::send_next_queued_() {
  if (this->pending_ || this->queue_count_ == 0) {
    return;
  }

  QueuedCommand &queued = this->command_queue_[this->queue_head_];
  this->send_payload_(queued.payload, queued.len);
  this->queue_head_ = static_cast<uint8_t>((this->queue_head_ + 1) % COMMAND_QUEUE_SIZE);
  this->queue_count_--;
}

void LevoitClassic300S::clear_pending_() {
  this->pending_ = false;
  this->pending_packet_id_ = 0;
  this->pending_command_ = 0;
  this->pending_payload_.clear();
  this->pending_since_ms_ = 0;
  this->retry_count_ = 0;
}

void LevoitClassic300S::retry_pending_() {
  if (!this->pending_) {
    return;
  }
  if ((millis() - this->pending_since_ms_) < this->command_timeout_ms_) {
    return;
  }

  if (this->retry_count_ >= this->max_retries_) {
    this->command_timeouts_++;
    ESP_LOGW(TAG, "Command %s (0x%04X) timed out after %u retries",
             this->command_to_str_(this->pending_command_), static_cast<unsigned>(this->pending_command_),
             static_cast<unsigned>(this->retry_count_));
    this->clear_pending_();
    return;
  }

  this->retry_count_++;
  this->retries_++;
  const uint8_t packet_id = this->next_packet_id_++;
  ESP_LOGD(TAG, "Retrying %s (0x%04X), attempt %u/%u", this->command_to_str_(this->pending_command_),
           static_cast<unsigned>(this->pending_command_), static_cast<unsigned>(this->retry_count_),
           static_cast<unsigned>(this->max_retries_));
  this->write_frame_(this->pending_payload_.data(), this->pending_payload_.size(), packet_id);
  this->pending_packet_id_ = packet_id;
  this->pending_since_ms_ = millis();
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------

void LevoitClassic300S::request_status() {
  if (this->passive_mode_) {
    return;
  }
  if (this->pending_ && this->pending_command_ == CMD_QUERY_STATUS) {
    return;
  }
  if (this->queue_contains_(CMD_QUERY_STATUS)) {
    return;
  }
  this->send_command_(CMD_QUERY_STATUS, nullptr, 0);
}

void LevoitClassic300S::set_power(bool on) {
  if (this->passive_mode_) {
    return;
  }
  if (on && !this->got_first_status_) {
    ESP_LOGW(TAG, "Power-on ignored: waiting for the first status frame from the MCU");
    return;
  }
  if (on && this->block_on_water_empty_ && (this->water_empty_ || this->tank_removed_)) {
    ESP_LOGW(TAG, "Power-on blocked by safety policy (water_empty=%s tank_removed=%s)",
             YESNO(this->water_empty_), YESNO(this->tank_removed_));
    return;
  }
  const uint8_t value = on ? 0x01 : 0x00;
  this->send_command_(CMD_POWER, &value, 1);
  // Optimistic state so a target change issued immediately after power-on is
  // not rejected while waiting for the next STATUS.  A NACK restores the
  // last reported value.
  this->power_state_ = on;
  if (!on) {
    this->mist_active_ = false;
    this->target_stop_active_ = false;
  } else if (this->desired_target_set_ &&
             this->desired_target_humidity_ != this->reported_target_humidity_ &&
             (this->work_mode_ == WorkMode::AUTO || this->work_mode_ == WorkMode::SLEEP)) {
    // Apply the target that was stored while the appliance was off.
    this->set_target_humidity(this->desired_target_humidity_);
  }
}

void LevoitClassic300S::set_display(bool on) {
  const uint8_t value = on ? 0x64 : 0x00;
  this->send_command_(CMD_DISPLAY, &value, 1);
}

void LevoitClassic300S::set_night_light(uint8_t percent) {
  if (percent > 100) {
    percent = 100;
  }
  const uint8_t data[2] = {0x01, percent};
  this->send_command_(CMD_NIGHT_LIGHT, data, 2);
}

void LevoitClassic300S::set_stop_at_target(bool on) {
  const uint8_t value = on ? 0x01 : 0x00;
  this->send_command_(CMD_STOP_AT_TARGET, &value, 1);
}

void LevoitClassic300S::set_timer_logo(bool on) {
  const uint8_t value = on ? 0x01 : 0x00;
  this->send_command_(CMD_TIMER_LOGO, &value, 1);
}

void LevoitClassic300S::set_manual_level(uint8_t level) {
  if (level < 1) {
    level = 1;
  }
  if (level > 9) {
    level = 9;
  }
  if (this->block_mist_without_water_ && (this->water_empty_ || this->tank_removed_)) {
    ESP_LOGW(TAG, "Manual mist command blocked by safety policy (water_empty=%s tank_removed=%s)",
             YESNO(this->water_empty_), YESNO(this->tank_removed_));
    return;
  }
  const uint8_t data[3] = {0x00, 0x01, level};
  this->send_command_(CMD_MANUAL_MODE, data, 3);
  this->manual_level_ = level;
}

bool LevoitClassic300S::set_target_humidity(uint8_t percent) {
  if (percent < 30) {
    percent = 30;
  }
  if (percent > 80) {
    percent = 80;
  }

  // The number entity can always store a target, even when the appliance is
  // off or in MANUAL.  MANUAL does not use a humidity target; the stored value
  // is applied when the user switches to AUTO or SLEEP.
  this->desired_target_humidity_ = percent;
  this->desired_target_set_ = true;

  if (!this->got_first_status_) {
    ESP_LOGI(TAG, "Target humidity stored: %u%% (waiting for first status)", static_cast<unsigned>(percent));
    return true;
  }
  if (!this->power_state_) {
    ESP_LOGI(TAG, "Target humidity stored: %u%% (appliance is off; will apply on power-on)", static_cast<unsigned>(percent));
    return true;
  }
  if (this->work_mode_ == WorkMode::MANUAL) {
    ESP_LOGI(TAG, "Target humidity stored: %u%% (MANUAL mode does not use it; will apply in AUTO/SLEEP)",
             static_cast<unsigned>(percent));
    return true;
  }
  if (this->work_mode_ != WorkMode::AUTO && this->work_mode_ != WorkMode::SLEEP) {
    ESP_LOGI(TAG, "Target humidity stored: %u%% (mode unknown; will apply in AUTO/SLEEP)", static_cast<unsigned>(percent));
    return true;
  }
  if (this->block_mist_without_water_ && (this->water_empty_ || this->tank_removed_)) {
    ESP_LOGW(TAG, "Target humidity stored: %u%% (water_empty=%s tank_removed=%s; not sent)",
             static_cast<unsigned>(percent), YESNO(this->water_empty_), YESNO(this->tank_removed_));
    return true;
  }

  // In AUTO/SLEEP the target travels inside the mode command
  // (0x4080/0x4082) with its +/-5 % band, matching the route used by the
  // stock firmware.  The low-level 0xA2E8 command is kept for diagnostics.
  this->send_mode_sync_preamble();
  if (this->work_mode_ == WorkMode::AUTO) {
    this->set_auto_target(percent);
  } else {
    this->set_sleep_target(percent);
  }
  ESP_LOGI(TAG, "Target humidity set to %u%% in %s mode", static_cast<unsigned>(percent),
           this->mode_to_str_(this->work_mode_));
  return true;
}

void LevoitClassic300S::set_auto_target(uint8_t percent) {
  if (percent < 30) {
    percent = 30;
  }
  if (percent > 80) {
    percent = 80;
  }
  if (this->block_mist_without_water_ && (this->water_empty_ || this->tank_removed_)) {
    ESP_LOGW(TAG, "Auto mode command blocked by safety policy (water_empty=%s tank_removed=%s)",
             YESNO(this->water_empty_), YESNO(this->tank_removed_));
    return;
  }
  const uint8_t low = percent > 5 ? static_cast<uint8_t>(percent - 5) : 0;
  const uint8_t high = percent < 95 ? static_cast<uint8_t>(percent + 5) : 100;
  const uint8_t data[6] = {percent, low, high, 0x09, 0x05, 0x01};
  this->send_command_(CMD_AUTO_MODE, data, 6);
  this->auto_target_ = percent;
}

void LevoitClassic300S::set_sleep_target(uint8_t percent) {
  if (percent < 30) {
    percent = 30;
  }
  if (percent > 80) {
    percent = 80;
  }
  if (this->block_mist_without_water_ && (this->water_empty_ || this->tank_removed_)) {
    ESP_LOGW(TAG, "Sleep mode command blocked by safety policy (water_empty=%s tank_removed=%s)",
             YESNO(this->water_empty_), YESNO(this->tank_removed_));
    return;
  }
  const uint8_t low = percent > 5 ? static_cast<uint8_t>(percent - 5) : 0;
  const uint8_t high = percent < 95 ? static_cast<uint8_t>(percent + 5) : 100;
  const uint8_t data[6] = {percent, low, high, 0x09, 0x05, 0x01};
  this->send_command_(CMD_SLEEP_MODE, data, 6);
  this->sleep_target_ = percent;
}

void LevoitClassic300S::send_mode_sync_preamble() {
  // Stock firmware sends this sync/object preamble before switching between
  // AUTO / MANUAL / SLEEP.  The exact purpose of the fields is not decoded,
  // but the sequence is documented and observed on hardware.
  const uint8_t data[6] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x00};
  this->send_command_(CMD_SYNC_PREAMBLE, data, 6);
}

void LevoitClassic300S::set_mode(WorkMode mode, uint8_t target_or_level) {
  if (this->passive_mode_) {
    return;
  }
  if (this->block_mist_without_water_ && (this->water_empty_ || this->tank_removed_)) {
    ESP_LOGW(TAG, "Mode change blocked by safety policy (water_empty=%s tank_removed=%s)",
             YESNO(this->water_empty_), YESNO(this->tank_removed_));
    return;
  }

  this->send_mode_sync_preamble();
  const uint8_t target = this->desired_target_set_ ? this->desired_target_humidity_ : target_or_level;
  switch (mode) {
    case WorkMode::AUTO:
      this->set_auto_target(target);
      break;
    case WorkMode::MANUAL:
      this->set_manual_level(target_or_level);
      break;
    case WorkMode::SLEEP:
      this->set_sleep_target(target);
      break;
    default:
      ESP_LOGW(TAG, "Refusing to set unknown work mode 0x%02X", static_cast<unsigned>(mode));
      return;
  }
  // Optimistic mode so a target change issued immediately after selecting
  // AUTO/SLEEP is not rejected while waiting for the next STATUS.
  this->work_mode_ = mode;
}

void LevoitClassic300S::set_timer_minutes(uint16_t minutes) {
  if (minutes > 720) {
    minutes = 720;
  }
  if (minutes == 0) {
    this->timer_active_ = false;
    this->timer_minutes_ = 0;
    this->timer_end_ms_ = 0;
    this->set_timer_logo(false);
    return;
  }
  this->timer_active_ = true;
  this->timer_minutes_ = minutes;
  this->timer_end_ms_ = millis() + (static_cast<uint32_t>(minutes) * 60000UL);
  this->set_timer_logo(true);
  ESP_LOGI(TAG, "Timer started: %u minutes", static_cast<unsigned>(minutes));
}

void LevoitClassic300S::reset_maintenance_counter() {
  this->run_hours_ = 0.0f;
  this->run_hours_pref_.save(&this->run_hours_);
  if (this->run_hours_sensor_ != nullptr) {
    this->run_hours_sensor_->publish_state(0.0f);
  }
  ESP_LOGI(TAG, "Maintenance runtime counter reset");
}

// ---------------------------------------------------------------------------
// Periodic housekeeping
// ---------------------------------------------------------------------------

void LevoitClassic300S::update_comm_state_() {
  if ((millis() - this->last_comm_check_ms_) < 1000) {
    return;
  }
  this->last_comm_check_ms_ = millis();

  const CommState state = this->comm_state();
  const bool ok = (state == CommState::OK);
  if (ok != this->comm_ok_) {
    this->comm_ok_ = ok;
    if (this->comm_ok_binary_sensor_ != nullptr) {
      this->comm_ok_binary_sensor_->publish_state(ok);
    }
  }
  if (this->comm_state_text_sensor_ != nullptr) {
    this->comm_state_text_sensor_->publish_state(this->comm_state_to_str_(state));
  }

  if (state == CommState::STALE) {
    this->send_fail_safe_();
  }
}

void LevoitClassic300S::send_fail_safe_() {
  if (!this->fail_safe_ || this->fail_safe_sent_ || this->passive_mode_) {
    return;
  }
  ESP_LOGW(TAG, "Link lost for more than %" PRIu32 " ms: sending fail-safe power OFF",
           this->status_timeout_ms_);
  // Force the OFF command regardless of the water/tank safety policy: turning
  // the appliance off is always safe.
  const uint8_t value = 0x00;
  this->send_command_(CMD_POWER, &value, 1);
  this->fail_safe_sent_ = true;
}

void LevoitClassic300S::check_timer_() {
  if (!this->timer_active_) {
    return;
  }
  if (static_cast<int32_t>(millis() - this->timer_end_ms_) < 0) {
    return;
  }
  ESP_LOGI(TAG, "Timer expired: switching the appliance OFF");
  this->timer_active_ = false;
  this->timer_minutes_ = 0;
  this->timer_end_ms_ = 0;
  this->set_power(false);
  this->set_timer_logo(false);
  this->publish_status_();
}

void LevoitClassic300S::update_run_hours_() {
  const uint32_t now = millis();
  if (this->last_run_tick_ms_ == 0) {
    this->last_run_tick_ms_ = now;
    return;
  }
  const uint32_t delta = now - this->last_run_tick_ms_;
  this->last_run_tick_ms_ = now;

  if (!this->mist_active_) {
    return;
  }

  this->run_hours_ += static_cast<float>(delta) / 3600000.0f;

  static uint32_t last_publish_ms = 0;
  if ((now - last_publish_ms) >= 60000) {
    last_publish_ms = now;
    if (this->run_hours_sensor_ != nullptr) {
      this->run_hours_sensor_->publish_state(this->run_hours_);
    }
    this->run_hours_pref_.save(&this->run_hours_);
  }
}

// ---------------------------------------------------------------------------
// State publishing
// ---------------------------------------------------------------------------

void LevoitClassic300S::publish_target_humidity_() {
  if (this->target_humidity_sensor_ != nullptr) {
    this->target_humidity_sensor_->publish_state(this->reported_target_humidity_);
  }
  // The number platform listens to this callback and republishes the
  // authoritative value, so a rejected command does not leave the UI showing
  // an optimistic value.
  this->status_callback_.call();
}

void LevoitClassic300S::publish_status_() {
  if (this->current_humidity_sensor_ != nullptr) {
    this->current_humidity_sensor_->publish_state(this->current_humidity_);
  }
  if (this->target_humidity_sensor_ != nullptr) {
    this->target_humidity_sensor_->publish_state(this->reported_target_humidity_);
  }
  if (this->temperature_sensor_ != nullptr) {
    this->temperature_sensor_->publish_state(this->temperature_c_);
  }
  if (this->night_light_sensor_ != nullptr) {
    this->night_light_sensor_->publish_state(this->night_light_level_);
  }
  if (this->output_level_sensor_ != nullptr) {
    this->output_level_sensor_->publish_state(this->output_level_);
  }
  if (this->run_hours_sensor_ != nullptr) {
    this->run_hours_sensor_->publish_state(this->run_hours_);
  }

  if (this->power_binary_sensor_ != nullptr) {
    this->power_binary_sensor_->publish_state(this->power_state_);
  }
  if (this->tank_removed_binary_sensor_ != nullptr) {
    this->tank_removed_binary_sensor_->publish_state(this->tank_removed_);
  }
  if (this->water_empty_binary_sensor_ != nullptr) {
    this->water_empty_binary_sensor_->publish_state(this->water_empty_);
  }
  if (this->mist_active_binary_sensor_ != nullptr) {
    this->mist_active_binary_sensor_->publish_state(this->mist_active_);
  }
  if (this->display_binary_sensor_ != nullptr) {
    this->display_binary_sensor_->publish_state(this->display_state_);
  }
  if (this->target_stop_active_binary_sensor_ != nullptr) {
    this->target_stop_active_binary_sensor_->publish_state(this->target_stop_active_);
  }
  if (this->error_binary_sensor_ != nullptr) {
    this->error_binary_sensor_->publish_state(this->error_code_ != 0);
  }

  if (this->mode_text_sensor_ != nullptr) {
    this->mode_text_sensor_->publish_state(this->mode_to_str_(this->work_mode_));
  }
  if (this->error_text_sensor_ != nullptr) {
    this->error_text_sensor_->publish_state(this->error_to_str_(this->error_code_));
  }
  if (this->comm_state_text_sensor_ != nullptr) {
    this->comm_state_text_sensor_->publish_state(this->comm_state_to_str_(this->comm_state()));
  }
  if (this->last_rx_frame_text_sensor_ != nullptr) {
    this->last_rx_frame_text_sensor_->publish_state(this->last_rx_frame_);
  }
  if (this->last_tx_frame_text_sensor_ != nullptr) {
    this->last_tx_frame_text_sensor_->publish_state(this->last_tx_frame_);
  }

  this->publish_diagnostics_();
  this->status_callback_.call();
}

void LevoitClassic300S::publish_diagnostics_() {
  if (this->tx_frames_sensor_ != nullptr) {
    this->tx_frames_sensor_->publish_state(this->tx_frames_);
  }
  if (this->rx_frames_sensor_ != nullptr) {
    this->rx_frames_sensor_->publish_state(this->rx_frames_);
  }
  if (this->checksum_errors_sensor_ != nullptr) {
    this->checksum_errors_sensor_->publish_state(this->checksum_errors_);
  }
  if (this->rx_timeouts_sensor_ != nullptr) {
    this->rx_timeouts_sensor_->publish_state(this->rx_timeouts_);
  }
  if (this->unknown_frames_sensor_ != nullptr) {
    this->unknown_frames_sensor_->publish_state(this->unknown_frames_);
  }
  if (this->nacks_sensor_ != nullptr) {
    this->nacks_sensor_->publish_state(this->nacks_);
  }
  if (this->retries_sensor_ != nullptr) {
    this->retries_sensor_->publish_state(this->retries_);
  }
  if (this->command_timeouts_sensor_ != nullptr) {
    this->command_timeouts_sensor_->publish_state(this->command_timeouts_);
  }
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

CommState LevoitClassic300S::comm_state() const {
  if (this->passive_mode_) {
    return CommState::PASSIVE;
  }
  if (!this->got_first_status_) {
    return CommState::NO_DATA;
  }
  if ((millis() - this->last_status_ms_) > this->status_timeout_ms_) {
    return CommState::STALE;
  }
  return CommState::OK;
}

const char *LevoitClassic300S::mode_to_str_(WorkMode mode) {
  switch (mode) {
    case WorkMode::AUTO:
      return "AUTO";
    case WorkMode::MANUAL:
      return "MANUAL";
    case WorkMode::SLEEP:
      return "SLEEP";
    default:
      return "UNKNOWN";
  }
}

const char *LevoitClassic300S::comm_state_to_str_(CommState state) {
  switch (state) {
    case CommState::OK:
      return "OK";
    case CommState::STALE:
      return "STALE";
    case CommState::PASSIVE:
      return "PASSIVE";
    default:
      return "NO_DATA";
  }
}

const char *LevoitClassic300S::error_to_str_(uint8_t code) {
  switch (code) {
    case 0x00:
      return "OK";
    case 0x01:
      return "E1: tank sensor / tank presence fault (candidate)";
    case 0x02:
      return "E2: fault code candidate (not decoded)";
    default:
      return "Unknown error code";
  }
}

const char *LevoitClassic300S::command_to_str_(uint16_t command) {
  switch (command) {
    case CMD_POWER:
      return "power";
    case CMD_TARGET_HUMIDITY:
      return "target_humidity";
    case CMD_NIGHT_LIGHT:
      return "night_light";
    case CMD_DISPLAY:
      return "display";
    case CMD_MANUAL_MODE:
      return "manual_mode";
    case CMD_STOP_AT_TARGET:
      return "stop_at_target";
    case CMD_TIMER_LOGO:
      return "timer_logo";
    case CMD_AUTO_MODE:
      return "auto_mode";
    case CMD_SLEEP_MODE:
      return "sleep_mode";
    case CMD_QUERY_STATUS:
      return "query_status";
    case CMD_SYNC_PREAMBLE:
      return "sync_preamble";
    case CMD_PRODUCTION_RESULT:
      return "production_result";
    case CMD_PRODUCTION_PROGRESS:
      return "production_progress";
    case CMD_REBOOT_MCU:
      return "reboot_mcu";
    case CMD_UART_TEST:
      return "uart_test";
    default:
      return "unknown";
  }
}

uint16_t LevoitClassic300S::command_from_payload_(const uint8_t *payload, size_t len) {
  return a5::command_from_payload(payload, len);
}

std::string LevoitClassic300S::frame_to_hex_(const uint8_t *data, size_t len) const {
  std::string out;
  out.reserve(len * 3);
  char buf[4];
  for (size_t i = 0; i < len; i++) {
    snprintf(buf, sizeof(buf), "%02X", data[i]);
    if (i > 0) {
      out += ' ';
    }
    out += buf;
  }
  return out;
}

}  // namespace levoit_classic_300s
}  // namespace esphome
