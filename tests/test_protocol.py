#!/usr/bin/env python3
"""Unit tests for the A5 decoder and the MCU simulator.

Run from the repository root:
    python3 -m unittest discover -s tests -p "test_*.py" -v
"""

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

from protocol_decoder import (  # noqa: E402
    COMMAND_IDS,
    Frame,
    decode_payload,
    decode_status,
    encode_command,
    encode_frame,
    parse_frame,
    parse_stream,
)
from mcu_simulator import A5MCUSimulator, MCUState  # noqa: E402


class TestFrames(unittest.TestCase):
    def test_power_on_encoding(self):
        frame = encode_command(COMMAND_IDS["power"], b"\x01", packet_id=1)
        self.assertEqual(
            frame.hex(" ").upper(),
            "A5 22 01 05 00 90 01 00 A0 00 01",
        )

    def test_query_status_encoding(self):
        frame = encode_command(COMMAND_IDS["query_status"], b"", packet_id=2)
        self.assertEqual(
            frame.hex(" ").upper(),
            "A5 22 02 04 00 6D 01 84 40 00",
        )

    def test_parse_power_frame(self):
        raw = bytes.fromhex("A5 22 01 05 00 90 01 00 A0 00 01")
        frame = parse_frame(raw)
        self.assertEqual(frame.frame_type, 0x22)
        self.assertEqual(frame.packet_id, 1)
        self.assertEqual(frame.command, 0xA000)
        decoded = decode_payload(frame)
        self.assertTrue(decoded["power"])

    def test_parse_stream_skips_garbage(self):
        raw = bytes.fromhex("00 FF A5 22 01 05 00 90 01 00 A0 00 01 99")
        frames = parse_stream(raw)
        self.assertEqual(len(frames), 1)
        self.assertEqual(frames[0].command, 0xA000)

    def test_bad_checksum_rejected(self):
        raw = bytearray.fromhex("A5 22 01 05 00 90 01 00 A0 00 01")
        raw[5] ^= 0xFF
        with self.assertRaises(ValueError):
            parse_frame(bytes(raw))

    def test_status_decode(self):
        payload = bytes(
            [0x01, 0x85, 0x40, 0x00, 0x0D, 0x00, 0x01, 0x01, 0x00, 0x00,
             0x00, 0x64, 0x00, 0x2D, 0x34, 0x15, 0x00, 0x00, 0x00, 0x00]
        )
        status = decode_status(payload)
        self.assertTrue(status["power"])
        self.assertEqual(status["mode"], "AUTO")
        self.assertEqual(status["target_humidity"], 45)
        self.assertEqual(status["current_humidity"], 52)
        self.assertEqual(status["temperature_c"], 21)
        self.assertEqual(status["display"], "on")
        self.assertEqual(status["error"], "OK")


class TestSimulator(unittest.TestCase):
    def setUp(self):
        self.sim = A5MCUSimulator(MCUState(current_humidity=52))

    def test_query_returns_status_reply(self):
        request = encode_command(COMMAND_IDS["query_status"], b"", 1)
        response = self.sim.feed(request)
        frame = parse_frame(response)
        self.assertEqual(frame.frame_type, 0x12)
        self.assertEqual(frame.packet_id, 1)
        self.assertEqual(len(frame.payload), 20)
        status = decode_status(frame.payload)
        self.assertEqual(status["current_humidity"], 52)

    def test_power_on_ack(self):
        request = encode_command(COMMAND_IDS["power"], b"\x01", 2)
        response = self.sim.feed(request)
        frame = parse_frame(response)
        self.assertEqual(frame.frame_type, 0x12)
        self.assertEqual(frame.payload[3], 0x00)
        self.assertTrue(self.sim.state.power)

    def test_target_humidity_range(self):
        ok = encode_command(COMMAND_IDS["target_humidity"], b"\x00\x37", 3)
        self.assertEqual(parse_frame(self.sim.feed(ok)).frame_type, 0x12)
        self.assertEqual(self.sim.state.target_humidity, 55)

        bad = encode_command(COMMAND_IDS["target_humidity"], b"\x00\x5A", 4)
        frame = parse_frame(self.sim.feed(bad))
        self.assertEqual(frame.frame_type, 0x52)
        self.assertEqual(frame.payload[3], 0x34)

    def test_display_only_binary(self):
        bad = encode_command(COMMAND_IDS["display"], b"\x19", 5)
        frame = parse_frame(self.sim.feed(bad))
        self.assertEqual(frame.frame_type, 0x52)
        self.assertEqual(frame.payload[3], 0x34)

        ok = encode_command(COMMAND_IDS["display"], b"\x64", 6)
        frame = parse_frame(self.sim.feed(ok))
        self.assertEqual(frame.frame_type, 0x12)
        self.assertTrue(self.sim.state.display)

    def test_manual_level_range(self):
        bad = encode_command(COMMAND_IDS["manual_mode"], b"\x00\x01\x0A", 7)
        frame = parse_frame(self.sim.feed(bad))
        self.assertEqual(frame.frame_type, 0x52)
        self.assertEqual(frame.payload[3], 0x34)

        ok = encode_command(COMMAND_IDS["manual_mode"], b"\x00\x01\x07", 8)
        frame = parse_frame(self.sim.feed(ok))
        self.assertEqual(frame.frame_type, 0x12)
        self.assertEqual(self.sim.state.mode, 1)
        self.assertEqual(self.sim.state.manual_level, 7)

    def test_power_on_blocked_without_water(self):
        self.sim.state.water_empty = True
        request = encode_command(COMMAND_IDS["power"], b"\x01", 9)
        frame = parse_frame(self.sim.feed(request))
        self.assertEqual(frame.frame_type, 0x52)
        self.assertEqual(frame.payload[3], 0x14)
        self.assertFalse(self.sim.state.power)

    def test_short_events(self):
        frame = parse_frame(self.sim.short_event(0x02, 0x02))
        decoded = decode_payload(frame)
        self.assertIn("5 s", decoded["event"])

        frame = parse_frame(self.sim.short_event(0x03, 0x04))
        decoded = decode_payload(frame)
        self.assertIn("15 s", decoded["event"])


if __name__ == "__main__":
    unittest.main()
