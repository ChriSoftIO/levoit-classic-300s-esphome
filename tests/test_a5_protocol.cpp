// Host-side unit tests for the standalone A5 frame helpers.
//
// Build and run from the repository root:
//   g++ -std=c++17 -Wall -Wextra -o /tmp/test_a5_protocol tests/test_a5_protocol.cpp
//   /tmp/test_a5_protocol

#include "../components/levoit_classic_300s/a5_protocol.h"

#include <cassert>
#include <cstdio>
#include <cstring>

using namespace esphome::levoit_classic_300s::a5;

static void test_power_on_frame() {
  const uint8_t payload[] = {0x01, 0x00, 0xA0, 0x00, 0x01};
  const uint8_t expected[] = {0xA5, 0x22, 0x01, 0x05, 0x00, 0x90,
                              0x01, 0x00, 0xA0, 0x00, 0x01};

  uint8_t frame[32];
  const size_t len = build_frame(frame, sizeof(frame), TYPE_COMMAND, 1, payload,
                                 sizeof(payload));

  assert(len == sizeof(expected));
  assert(std::memcmp(frame, expected, sizeof(expected)) == 0);
  assert(validate_frame(frame, len));
  assert(command_from_payload(payload, sizeof(payload)) == 0xA000);
}

static void test_query_status_frame() {
  const uint8_t payload[] = {0x01, 0x84, 0x40, 0x00};
  const uint8_t expected[] = {0xA5, 0x22, 0x02, 0x04, 0x00, 0x6D,
                              0x01, 0x84, 0x40, 0x00};

  uint8_t frame[32];
  const size_t len = build_frame(frame, sizeof(frame), TYPE_COMMAND, 2, payload,
                                 sizeof(payload));

  assert(len == sizeof(expected));
  assert(std::memcmp(frame, expected, sizeof(expected)) == 0);
  assert(validate_frame(frame, len));
  assert(command_from_payload(payload, sizeof(payload)) == 0x4084);
}

static void test_status_frame() {
  // A 20-byte status object: power on, no water/tank alarms, display on,
  // target 45 %, current 52 %, 21 C, AUTO, output 0, night light 0, no error.
  const uint8_t payload[20] = {0x01, 0x85, 0x40, 0x00, 0x0D, 0x00, 0x01,
                               0x01, 0x00, 0x00, 0x00, 0x64, 0x00, 0x2D,
                               0x34, 0x15, 0x00, 0x00, 0x00, 0x00};

  uint8_t frame[64];
  const size_t len = build_frame(frame, sizeof(frame), TYPE_STATUS, 0, payload,
                                 sizeof(payload));

  assert(len == 26);
  assert(validate_frame(frame, len));
  assert(frame[0] == MAGIC);
  assert(frame[1] == TYPE_STATUS);
  assert(frame[3] == 20);
  assert(frame[4] == 0);
}

static void test_invalid_frames() {
  const uint8_t payload[] = {0x01, 0x00, 0xA0, 0x00, 0x01};
  uint8_t frame[32];
  const size_t len = build_frame(frame, sizeof(frame), TYPE_COMMAND, 1, payload,
                                 sizeof(payload));

  // Bad magic.
  uint8_t bad_magic[32];
  std::memcpy(bad_magic, frame, len);
  bad_magic[0] = 0x00;
  assert(!validate_frame(bad_magic, len));

  // Bad checksum.
  uint8_t bad_checksum[32];
  std::memcpy(bad_checksum, frame, len);
  bad_checksum[5] ^= 0xFF;
  assert(!validate_frame(bad_checksum, len));

  // Length mismatch.
  assert(!validate_frame(frame, len - 1));
  assert(!validate_frame(frame, len + 1));

  // Oversized payload is rejected by the builder.
  uint8_t oversized[MAX_PAYLOAD + 1] = {0};
  assert(build_frame(frame, sizeof(frame), TYPE_COMMAND, 1, oversized,
                     sizeof(oversized)) == 0);
}

int main() {
  test_power_on_frame();
  test_query_status_frame();
  test_status_frame();
  test_invalid_frames();
  std::printf("All A5 protocol tests passed\n");
  return 0;
}
