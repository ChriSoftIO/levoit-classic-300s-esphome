#pragma once

// Standalone A5 frame helpers.
//
// This header deliberately has no ESPHome dependency so the frame format can
// be unit-tested on a normal host compiler.  The component uses these helpers
// for both directions of the UART link.

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace esphome {
namespace levoit_classic_300s {
namespace a5 {

static constexpr uint8_t MAGIC = 0xA5;
static constexpr uint8_t TYPE_COMMAND = 0x22;
static constexpr uint8_t TYPE_REPLY = 0x12;
static constexpr uint8_t TYPE_NACK = 0x52;
static constexpr uint8_t TYPE_STATUS = 0x02;

static constexpr size_t HEADER_LEN = 6;
static constexpr size_t MAX_PAYLOAD = 64;

/// Checksum of a frame without its checksum byte: 0xFF - (sum & 0xFF).
inline uint8_t compute_checksum(const uint8_t *frame, size_t len) {
  uint8_t sum = 0;
  for (size_t i = 0; i < len; i++) {
    sum += frame[i];
  }
  return static_cast<uint8_t>(0xFF - sum);
}

/// Build a complete frame into out.  Returns the frame length, or 0 on error.
inline size_t build_frame(uint8_t *out, size_t out_size, uint8_t type, uint8_t id,
                          const uint8_t *payload, size_t payload_len) {
  const size_t total = HEADER_LEN + payload_len;
  if (out == nullptr || payload_len > MAX_PAYLOAD || total > out_size) {
    return 0;
  }

  out[0] = MAGIC;
  out[1] = type;
  out[2] = id;
  out[3] = static_cast<uint8_t>(payload_len & 0xFF);
  out[4] = static_cast<uint8_t>((payload_len >> 8) & 0xFF);
  out[5] = 0;  // placeholder, filled after the payload is copied
  if (payload_len > 0 && payload != nullptr) {
    std::memcpy(out + HEADER_LEN, payload, payload_len);
  }
  out[5] = compute_checksum(out, total);
  return total;
}

/// Validate magic, declared length and checksum of a complete frame.
inline bool validate_frame(const uint8_t *frame, size_t len) {
  if (frame == nullptr || len < HEADER_LEN || frame[0] != MAGIC) {
    return false;
  }
  const size_t payload_len =
      static_cast<size_t>(frame[3]) | (static_cast<size_t>(frame[4]) << 8);
  if (payload_len > MAX_PAYLOAD || len != HEADER_LEN + payload_len) {
    return false;
  }
  uint8_t sum = 0;
  for (size_t i = 0; i < len; i++) {
    sum += frame[i];
  }
  return sum == 0xFF;
}

/// Command code from a transport-layer payload: 01 <cmd_lo> <cmd_hi> 00 ...
inline uint16_t command_from_payload(const uint8_t *payload, size_t len) {
  if (payload == nullptr || len < 3) {
    return 0;
  }
  return static_cast<uint16_t>(payload[1]) |
         (static_cast<uint16_t>(payload[2]) << 8);
}

}  // namespace a5
}  // namespace levoit_classic_300s
}  // namespace esphome
