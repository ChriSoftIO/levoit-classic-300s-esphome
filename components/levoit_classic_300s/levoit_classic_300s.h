#pragma once

// ESPHome external component for the Levoit Classic 300S humidifier.
//
// The appliance has a small SinOne SC92F84A 8051-class MCU that owns the
// humidifier hardware (ultrasonic transducer, fan, water/tank sensors,
// display, buttons and night light).  The original ESP32 module is only a
// network bridge and talks to that MCU over a 9600 8N1 UART using the
// proprietary "A5" frame format.
//
// This component replaces the ESP32 module firmware.  It parses the A5
// frames coming from the MCU, mirrors the appliance state in Home Assistant
// and sends the same commands the stock firmware sends.  The MCU keeps
// ownership of the low-level safety interlocks (water empty, tank removed,
// target-stop), so the ESP never drives an actuator directly.
//
// Protocol facts were obtained from the public, hardware-tested description
// at https://github.com/Taxom/levoit-classic-300s-uart-protocol
// (CC BY-NC-SA 4.0) and cross-checked against the disassembly of the
// Vesync-RTOS v3.0-831 firmware dump.  The component code itself is original.

#include "esphome/core/component.h"
#include "esphome/core/automation.h"
#include "esphome/core/preferences.h"
#include "esphome/components/uart/uart.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace esphome {
namespace levoit_classic_300s {

/// Version reported in the boot log and in the diagnostic text sensor.
static constexpr const char *COMPONENT_VERSION = "0.3.0";

/// Work modes reported by the MCU in status byte p[16].
enum class WorkMode : uint8_t {
  AUTO = 0x00,
  MANUAL = 0x01,
  SLEEP = 0x02,
  UNKNOWN = 0xFF,
};

/// A5 frame types observed on the UART.
enum class FrameType : uint8_t {
  COMMAND = 0x22,   // ESP -> MCU
  REPLY = 0x12,     // MCU -> ESP, short ACK or full status reply
  NACK = 0x52,      // MCU -> ESP, rejected command
  STATUS = 0x02,    // MCU -> ESP, spontaneous full status or short event
};

/// Overall link state, exposed as a diagnostic text sensor.
enum class CommState : uint8_t {
  NO_DATA,   // no status frame received yet
  OK,        // status frames arriving within the timeout
  STALE,     // no status frame for longer than status_timeout
  PASSIVE,   // passive monitor mode: never transmit
};

/// Parser states for the A5 frame header.
enum class ParserState : uint8_t {
  MAGIC,
  TYPE,
  ID,
  LEN_LO,
  LEN_HI,
  CHECKSUM,
  PAYLOAD,
};

class LevoitClassic300S : public Component, public uart::UARTDevice {
 public:
  void setup() override;
  void loop() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  // ---- configuration -----------------------------------------------------
  void set_status_interval(uint32_t interval_ms) { this->status_interval_ms_ = interval_ms; }
  void set_command_timeout(uint32_t timeout_ms) { this->command_timeout_ms_ = timeout_ms; }
  void set_max_retries(uint8_t retries) { this->max_retries_ = retries; }
  void set_status_timeout(uint32_t timeout_ms) { this->status_timeout_ms_ = timeout_ms; }
  void set_passive_mode(bool passive) { this->passive_mode_ = passive; }
  void set_debug_frames(bool debug) { this->debug_frames_ = debug; }
  void set_fail_safe(bool enabled) { this->fail_safe_ = enabled; }
  void set_block_on_water_empty(bool block) { this->block_on_water_empty_ = block; }
  void set_block_mist_without_water(bool block) { this->block_mist_without_water_ = block; }

  // ---- read-only entities (nested under the hub in YAML) -----------------
  void set_current_humidity_sensor(sensor::Sensor *s) { this->current_humidity_sensor_ = s; }
  void set_target_humidity_sensor(sensor::Sensor *s) { this->target_humidity_sensor_ = s; }
  void set_temperature_sensor(sensor::Sensor *s) { this->temperature_sensor_ = s; }
  void set_night_light_sensor(sensor::Sensor *s) { this->night_light_sensor_ = s; }
  void set_output_level_sensor(sensor::Sensor *s) { this->output_level_sensor_ = s; }
  void set_run_hours_sensor(sensor::Sensor *s) { this->run_hours_sensor_ = s; }

  // Diagnostic counters (optional; all are plain sensor platforms).
  void set_tx_frames_sensor(sensor::Sensor *s) { this->tx_frames_sensor_ = s; }
  void set_rx_frames_sensor(sensor::Sensor *s) { this->rx_frames_sensor_ = s; }
  void set_checksum_errors_sensor(sensor::Sensor *s) { this->checksum_errors_sensor_ = s; }
  void set_rx_timeouts_sensor(sensor::Sensor *s) { this->rx_timeouts_sensor_ = s; }
  void set_unknown_frames_sensor(sensor::Sensor *s) { this->unknown_frames_sensor_ = s; }
  void set_nacks_sensor(sensor::Sensor *s) { this->nacks_sensor_ = s; }
  void set_retries_sensor(sensor::Sensor *s) { this->retries_sensor_ = s; }
  void set_command_timeouts_sensor(sensor::Sensor *s) { this->command_timeouts_sensor_ = s; }

  void set_power_binary_sensor(binary_sensor::BinarySensor *s) { this->power_binary_sensor_ = s; }
  void set_tank_removed_binary_sensor(binary_sensor::BinarySensor *s) { this->tank_removed_binary_sensor_ = s; }
  void set_water_empty_binary_sensor(binary_sensor::BinarySensor *s) { this->water_empty_binary_sensor_ = s; }
  void set_mist_active_binary_sensor(binary_sensor::BinarySensor *s) { this->mist_active_binary_sensor_ = s; }
  void set_display_binary_sensor(binary_sensor::BinarySensor *s) { this->display_binary_sensor_ = s; }
  void set_target_stop_active_binary_sensor(binary_sensor::BinarySensor *s) { this->target_stop_active_binary_sensor_ = s; }
  void set_error_binary_sensor(binary_sensor::BinarySensor *s) { this->error_binary_sensor_ = s; }
  void set_comm_ok_binary_sensor(binary_sensor::BinarySensor *s) { this->comm_ok_binary_sensor_ = s; }

  void set_mode_text_sensor(text_sensor::TextSensor *s) { this->mode_text_sensor_ = s; }
  void set_error_text_sensor(text_sensor::TextSensor *s) { this->error_text_sensor_ = s; }
  void set_comm_state_text_sensor(text_sensor::TextSensor *s) { this->comm_state_text_sensor_ = s; }
  void set_component_version_text_sensor(text_sensor::TextSensor *s) { this->component_version_text_sensor_ = s; }
  void set_last_rx_frame_text_sensor(text_sensor::TextSensor *s) { this->last_rx_frame_text_sensor_ = s; }
  void set_last_tx_frame_text_sensor(text_sensor::TextSensor *s) { this->last_tx_frame_text_sensor_ = s; }

  // ---- commands used by the platform entities ---------------------------
  void request_status();
  void set_power(bool on);
  void set_display(bool on);
  void set_night_light(uint8_t percent);          // 0..100
  void set_stop_at_target(bool on);
  void set_timer_logo(bool on);
  void set_manual_level(uint8_t level);           // 1..9
  bool set_target_humidity(uint8_t percent);      // 30..80; stored always, sent in AUTO/SLEEP
  void set_auto_target(uint8_t percent);          // 30..80, command 0x4080
  void set_sleep_target(uint8_t percent);         // 30..80, command 0x4082
  void set_mode(WorkMode mode, uint8_t target_or_level);
  void send_mode_sync_preamble();
  void set_timer_minutes(uint16_t minutes);       // 0 disables; ESP-side timer
  void reset_maintenance_counter();

  // ---- decoded state getters --------------------------------------------
  bool power_state() const { return this->power_state_; }
  bool display_state() const { return this->display_state_; }
  bool stop_at_target_state() const { return this->stop_at_target_state_; }
  bool tank_removed() const { return this->tank_removed_; }
  bool water_empty() const { return this->water_empty_; }
  bool mist_active() const { return this->mist_active_; }
  bool target_stop_active() const { return this->target_stop_active_; }
  uint8_t night_light_level() const { return this->night_light_level_; }
  uint8_t manual_level() const { return this->manual_level_; }
  uint8_t auto_target() const { return this->auto_target_; }
  uint8_t sleep_target() const { return this->sleep_target_; }
  uint8_t target_humidity() const { return this->target_humidity_; }
  uint8_t desired_target_humidity() const { return this->desired_target_humidity_; }
  uint8_t current_humidity() const { return this->current_humidity_; }
  int8_t temperature_c() const { return this->temperature_c_; }
  uint8_t output_level() const { return this->output_level_; }
  uint8_t error_code() const { return this->error_code_; }
  WorkMode work_mode() const { return this->work_mode_; }
  bool got_first_status() const { return this->got_first_status_; }
  bool comm_ok() const { return this->comm_ok_; }
  CommState comm_state() const;
  float run_hours() const { return this->run_hours_; }
  uint16_t timer_minutes() const { return this->timer_minutes_; }
  bool timer_active() const { return this->timer_active_; }

  // ---- diagnostics -------------------------------------------------------
  uint32_t tx_frames() const { return this->tx_frames_; }
  uint32_t rx_frames() const { return this->rx_frames_; }
  uint32_t checksum_errors() const { return this->checksum_errors_; }
  uint32_t rx_timeouts() const { return this->rx_timeouts_; }
  uint32_t unknown_frames() const { return this->unknown_frames_; }
  uint32_t nacks() const { return this->nacks_; }
  uint32_t retries() const { return this->retries_; }
  uint32_t command_timeouts() const { return this->command_timeouts_; }
  uint8_t last_nack_code() const { return this->last_nack_code_; }
  const std::string &last_rx_frame() const { return this->last_rx_frame_; }
  const std::string &last_tx_frame() const { return this->last_tx_frame_; }

  // ---- status-change notification ---------------------------------------
  void add_on_status_callback(std::function<void()> &&callback) {
    this->status_callback_.add(std::move(callback));
  }

  // ---- physical power-button long-press events --------------------------
  Trigger<> *get_power_hold_5s_trigger() { return &this->power_hold_5s_trigger_; }
  Trigger<> *get_power_hold_15s_trigger() { return &this->power_hold_15s_trigger_; }

 protected:
  // ---- receive path ------------------------------------------------------
  void handle_incoming_byte_(uint8_t byte);
  void handle_frame_(const std::vector<uint8_t> &frame);
  void handle_status_payload_(const uint8_t *payload, size_t len);
  void handle_short_event_(const uint8_t *payload, size_t len);
  void reset_parser_();

  // ---- transmit path -----------------------------------------------------
  void send_payload_(const uint8_t *payload, size_t len);
  void send_command_(uint16_t command, const uint8_t *data, size_t len);
  void send_next_queued_();
  bool queue_contains_(uint16_t command) const;
  void write_frame_(const uint8_t *payload, size_t len, uint8_t packet_id);
  void retry_pending_();
  void clear_pending_();

  // Commands are serialized: only one frame is in flight at a time.  A small
  // fixed-size ring buffer avoids heap fragmentation and keeps the MCU from
  // receiving a burst of frames it cannot acknowledge fast enough.
  static constexpr uint8_t COMMAND_QUEUE_SIZE = 8;
  static constexpr uint8_t MAX_COMMAND_DATA = 8;
  struct QueuedCommand {
    uint16_t command;
    uint8_t len;
    uint8_t payload[4 + MAX_COMMAND_DATA];
  };
  QueuedCommand command_queue_[COMMAND_QUEUE_SIZE];
  uint8_t queue_head_{0};
  uint8_t queue_tail_{0};
  uint8_t queue_count_{0};

  // ---- state publishing --------------------------------------------------
  void publish_status_();
  void publish_target_humidity_();
  void publish_diagnostics_();
  void update_run_hours_();
  void update_comm_state_();
  void check_timer_();
  void send_fail_safe_();

  // ---- helpers -----------------------------------------------------------
  static const char *mode_to_str_(WorkMode mode);
  static const char *comm_state_to_str_(CommState state);
  static const char *error_to_str_(uint8_t code);
  static const char *command_to_str_(uint16_t command);
  static uint16_t command_from_payload_(const uint8_t *payload, size_t len);
  std::string frame_to_hex_(const uint8_t *data, size_t len) const;

  // ---- parser ------------------------------------------------------------
  ParserState parser_state_{ParserState::MAGIC};
  std::vector<uint8_t> rx_frame_;
  uint16_t rx_expected_len_{0};
  uint16_t rx_payload_index_{0};
  uint32_t last_rx_byte_ms_{0};

  // ---- configuration -----------------------------------------------------
  uint8_t next_packet_id_{1};
  uint32_t status_interval_ms_{15000};
  uint32_t command_timeout_ms_{1500};
  uint8_t max_retries_{2};
  uint32_t status_timeout_ms_{45000};
  bool passive_mode_{false};
  bool debug_frames_{false};
  bool fail_safe_{true};
  bool block_on_water_empty_{true};
  bool block_mist_without_water_{true};

  // ---- link state --------------------------------------------------------
  bool got_first_status_{false};
  bool comm_ok_{false};
  bool fail_safe_sent_{false};
  uint32_t last_status_ms_{0};
  uint32_t last_status_request_ms_{0};
  uint32_t last_comm_check_ms_{0};

  // ---- pending command ---------------------------------------------------
  bool pending_{false};
  uint8_t pending_packet_id_{0};
  uint16_t pending_command_{0};
  std::vector<uint8_t> pending_payload_;
  uint32_t pending_since_ms_{0};
  uint8_t retry_count_{0};
  uint8_t last_nack_code_{0};

  // ---- decoded appliance state ------------------------------------------
  bool power_state_{false};
  bool reported_power_state_{false};
  bool tank_removed_{false};
  bool water_empty_{false};
  bool target_stop_active_{false};
  bool display_state_{false};
  bool mist_active_{false};
  bool stop_at_target_state_{false};
  uint8_t target_humidity_{0};
  uint8_t reported_target_humidity_{0};
  uint8_t desired_target_humidity_{45};
  bool desired_target_set_{false};
  uint8_t current_humidity_{0};
  int8_t temperature_c_{0};
  WorkMode work_mode_{WorkMode::UNKNOWN};
  WorkMode reported_work_mode_{WorkMode::UNKNOWN};
  uint8_t output_level_{0};
  uint8_t manual_level_{5};
  uint8_t auto_target_{45};
  uint8_t sleep_target_{45};
  uint8_t night_light_level_{0};
  uint8_t error_code_{0};

  // ---- ESP-side timer ----------------------------------------------------
  bool timer_active_{false};
  uint16_t timer_minutes_{0};
  uint32_t timer_end_ms_{0};

  // ---- runtime-hours counter --------------------------------------------
  float run_hours_{0.0f};
  uint32_t last_run_tick_ms_{0};
  ESPPreferenceObject run_hours_pref_;

  // ---- entity pointers ---------------------------------------------------
  sensor::Sensor *current_humidity_sensor_{nullptr};
  sensor::Sensor *target_humidity_sensor_{nullptr};
  sensor::Sensor *temperature_sensor_{nullptr};
  sensor::Sensor *night_light_sensor_{nullptr};
  sensor::Sensor *output_level_sensor_{nullptr};
  sensor::Sensor *run_hours_sensor_{nullptr};
  sensor::Sensor *tx_frames_sensor_{nullptr};
  sensor::Sensor *rx_frames_sensor_{nullptr};
  sensor::Sensor *checksum_errors_sensor_{nullptr};
  sensor::Sensor *rx_timeouts_sensor_{nullptr};
  sensor::Sensor *unknown_frames_sensor_{nullptr};
  sensor::Sensor *nacks_sensor_{nullptr};
  sensor::Sensor *retries_sensor_{nullptr};
  sensor::Sensor *command_timeouts_sensor_{nullptr};

  binary_sensor::BinarySensor *power_binary_sensor_{nullptr};
  binary_sensor::BinarySensor *tank_removed_binary_sensor_{nullptr};
  binary_sensor::BinarySensor *water_empty_binary_sensor_{nullptr};
  binary_sensor::BinarySensor *mist_active_binary_sensor_{nullptr};
  binary_sensor::BinarySensor *display_binary_sensor_{nullptr};
  binary_sensor::BinarySensor *target_stop_active_binary_sensor_{nullptr};
  binary_sensor::BinarySensor *error_binary_sensor_{nullptr};
  binary_sensor::BinarySensor *comm_ok_binary_sensor_{nullptr};

  text_sensor::TextSensor *mode_text_sensor_{nullptr};
  text_sensor::TextSensor *error_text_sensor_{nullptr};
  text_sensor::TextSensor *comm_state_text_sensor_{nullptr};
  text_sensor::TextSensor *component_version_text_sensor_{nullptr};
  text_sensor::TextSensor *last_rx_frame_text_sensor_{nullptr};
  text_sensor::TextSensor *last_tx_frame_text_sensor_{nullptr};

  // ---- diagnostics counters ---------------------------------------------
  uint32_t tx_frames_{0};
  uint32_t rx_frames_{0};
  uint32_t checksum_errors_{0};
  uint32_t rx_timeouts_{0};
  uint32_t unknown_frames_{0};
  uint32_t nacks_{0};
  uint32_t retries_{0};
  uint32_t command_timeouts_{0};
  std::string last_rx_frame_;
  std::string last_tx_frame_;

  // ---- notifications -----------------------------------------------------
  CallbackManager<void()> status_callback_;
  Trigger<> power_hold_5s_trigger_;
  Trigger<> power_hold_15s_trigger_;
};

}  // namespace levoit_classic_300s
}  // namespace esphome
