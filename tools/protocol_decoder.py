#!/usr/bin/env python3
"""A5 UART protocol decoder / encoder for the Levoit Classic 300S.

The format was reconstructed from the Vesync-RTOS v3.0-831 firmware dump and
cross-checked against the public description at
https://github.com/Taxom/levoit-classic-300s-uart-protocol (CC BY-NC-SA 4.0).

Frame layout (all little-endian where multi-byte):

    0xA5 | type | packet_id | len_lo | len_hi | checksum | payload[len]

Checksum: the sum of every byte of the frame, checksum included, is 0xFF.

Usage:
    python3 protocol_decoder.py --hex "A5 22 01 05 00 90 01 00 A0 00 01"
    python3 protocol_decoder.py --file capture.bin
    python3 protocol_decoder.py --encode power=on
    python3 protocol_decoder.py --encode target_humidity=55 --packet-id 7
"""

from __future__ import annotations

import argparse
import json
import sys
from dataclasses import dataclass, field
from pathlib import Path

MAGIC = 0xA5
TYPE_COMMAND = 0x22
TYPE_REPLY = 0x12
TYPE_NACK = 0x52
TYPE_STATUS = 0x02
HEADER_LEN = 6
MAX_PAYLOAD = 64

COMMANDS = {
    0xA000: "power",
    0xA2E8: "target_humidity",
    0xA003: "night_light",
    0xA105: "display",
    0xA260: "manual_mode",
    0xA5E5: "stop_at_target",
    0xA26A: "timer_logo",
    0x4080: "auto_mode",
    0x4082: "sleep_mode",
    0x4084: "query_status",
    0xA129: "sync_preamble",
    0xD004: "production_result",
    0xD005: "production_progress",
    0xD007: "reboot_mcu",
    0xD101: "uart_test",
}
COMMAND_IDS = {name: code for code, name in COMMANDS.items()}

MODES = {0: "AUTO", 1: "MANUAL", 2: "SLEEP"}
ERRORS = {
    0x00: "OK",
    0x01: "E1: tank sensor / tank presence fault (candidate)",
    0x02: "E2: fault code candidate (not decoded)",
}
SHORT_EVENTS = {
    (0x02, 0x02): "power button held ~5 s (Wi-Fi pairing/reconnect)",
    (0x02, 0x03): "power button released after ~5 s",
    (0x03, 0x04): "power button held ~15 s (factory reset)",
}
NACK_CODES = {
    0x34: "value/range not supported",
    0x14: "rejected by state/interlock",
}


def checksum(frame_without_checksum: bytes) -> int:
    """Return the checksum byte for a frame that does not include it yet."""
    return 0xFF - (sum(frame_without_checksum) & 0xFF)


def encode_frame(frame_type: int, packet_id: int, payload: bytes) -> bytes:
    """Build a complete A5 frame."""
    if len(payload) > MAX_PAYLOAD:
        raise ValueError(f"payload too large: {len(payload)} > {MAX_PAYLOAD}")
    header = bytes(
        [
            MAGIC,
            frame_type & 0xFF,
            packet_id & 0xFF,
            len(payload) & 0xFF,
            (len(payload) >> 8) & 0xFF,
        ]
    )
    return header + bytes([checksum(header + payload)]) + payload


def encode_command(command: int | str, data: bytes = b"", packet_id: int = 1) -> bytes:
    """Build a command frame with the stock transport-layer wrapper."""
    if isinstance(command, str):
        if command not in COMMAND_IDS:
            raise ValueError(f"unknown command name: {command}")
        command = COMMAND_IDS[command]
    payload = bytes([0x01, command & 0xFF, (command >> 8) & 0xFF, 0x00]) + data
    return encode_frame(TYPE_COMMAND, packet_id, payload)


@dataclass
class Frame:
    frame_type: int
    packet_id: int
    payload: bytes
    raw: bytes

    @property
    def type_name(self) -> str:
        return {
            TYPE_COMMAND: "COMMAND",
            TYPE_REPLY: "REPLY",
            TYPE_NACK: "NACK",
            TYPE_STATUS: "STATUS",
        }.get(self.frame_type, f"0x{self.frame_type:02X}")

    @property
    def command(self) -> int | None:
        if len(self.payload) >= 3 and self.payload[0] == 0x01:
            return self.payload[1] | (self.payload[2] << 8)
        return None

    def as_dict(self) -> dict:
        return {
            "type": self.type_name,
            "type_code": self.frame_type,
            "packet_id": self.packet_id,
            "payload_hex": self.payload.hex(" ").upper(),
            "raw_hex": self.raw.hex(" ").upper(),
            "command": COMMANDS.get(self.command, f"0x{self.command:04X}")
            if self.command is not None
            else None,
            "decoded": decode_payload(self),
        }


def parse_frame(raw: bytes) -> Frame:
    """Parse one complete frame, raising ValueError on any inconsistency."""
    if len(raw) < HEADER_LEN:
        raise ValueError("frame shorter than the 6-byte header")
    if raw[0] != MAGIC:
        raise ValueError(f"bad magic 0x{raw[0]:02X}")
    payload_len = raw[3] | (raw[4] << 8)
    if payload_len > MAX_PAYLOAD:
        raise ValueError(f"payload length {payload_len} exceeds {MAX_PAYLOAD}")
    if len(raw) != HEADER_LEN + payload_len:
        raise ValueError(
            f"length mismatch: header says {payload_len}, frame has "
            f"{len(raw) - HEADER_LEN}"
        )
    if sum(raw) & 0xFF != 0xFF:
        raise ValueError(
            f"bad checksum: got 0x{raw[5]:02X}, expected "
            f"0x{checksum(raw[:5] + raw[6:]):02X}"
        )
    return Frame(raw[1], raw[2], raw[HEADER_LEN:], raw)


def parse_stream(data: bytes) -> list[Frame]:
    """Scan a byte stream for A5 frames, skipping garbage between frames."""
    frames: list[Frame] = []
    i = 0
    while i < len(data):
        if data[i] != MAGIC:
            i += 1
            continue
        if i + HEADER_LEN > len(data):
            break
        payload_len = data[i + 3] | (data[i + 4] << 8)
        total = HEADER_LEN + payload_len
        if payload_len > MAX_PAYLOAD or i + total > len(data):
            i += 1
            continue
        candidate = data[i : i + total]
        try:
            frames.append(parse_frame(candidate))
            i += total
        except ValueError:
            i += 1
    return frames


def decode_status(payload: bytes) -> dict:
    """Decode the 20-byte status object."""
    if len(payload) != 20:
        raise ValueError(f"status payload must be 20 bytes, got {len(payload)}")
    return {
        "power": bool(payload[7]),
        "tank_removed": bool(payload[8]),
        "water_empty": bool(payload[9]),
        "target_stop_active": bool(payload[10]),
        "display": "on" if payload[11] else "off",
        "display_raw": payload[11],
        "mist_active": bool(payload[12]),
        "target_humidity": payload[13],
        "current_humidity": payload[14],
        "temperature_c": payload[15] - 256 if payload[15] > 127 else payload[15],
        "mode": MODES.get(payload[16], f"UNKNOWN(0x{payload[16]:02X})"),
        "mode_raw": payload[16],
        "output_level": payload[17],
        "night_light": payload[18],
        "error": ERRORS.get(payload[19], f"UNKNOWN(0x{payload[19]:02X})"),
        "error_raw": payload[19],
        "raw": payload.hex(" ").upper(),
    }


def decode_command_payload(payload: bytes) -> dict:
    """Decode a command/reply transport payload."""
    if len(payload) < 4:
        return {"raw": payload.hex(" ").upper()}
    command = payload[1] | (payload[2] << 8)
    data = payload[4:]
    result = {
        "command": COMMANDS.get(command, f"0x{command:04X}"),
        "command_code": f"0x{command:04X}",
        "data_hex": data.hex(" ").upper(),
    }

    if command == 0xA000 and len(data) >= 1:
        result["power"] = bool(data[0])
    elif command == 0xA2E8 and len(data) >= 2:
        result["target_humidity"] = data[1]
    elif command == 0xA003 and len(data) >= 2:
        result["night_light"] = data[1]
    elif command == 0xA105 and len(data) >= 1:
        result["display"] = "on" if data[0] else "off"
        result["display_raw"] = data[0]
    elif command == 0xA260 and len(data) >= 3:
        result["mode"] = "MANUAL"
        result["manual_level"] = data[2]
    elif command == 0xA5E5 and len(data) >= 1:
        result["stop_at_target"] = bool(data[0])
    elif command == 0xA26A and len(data) >= 1:
        result["timer_logo"] = bool(data[0])
    elif command in (0x4080, 0x4082) and len(data) >= 6:
        result["target_humidity"] = data[0]
        result["band_low"] = data[1]
        result["band_high"] = data[2]
        result["extra"] = data[3:].hex(" ").upper()
    return result


def decode_payload(frame: Frame) -> dict:
    """Decode a frame according to its type and payload length."""
    if frame.frame_type == TYPE_COMMAND:
        return decode_command_payload(frame.payload)
    if frame.frame_type == TYPE_REPLY:
        if len(frame.payload) == 4:
            command = frame.payload[1] | (frame.payload[2] << 8)
            return {
                "ack": True,
                "command": COMMANDS.get(command, f"0x{command:04X}"),
                "command_code": f"0x{command:04X}",
            }
        if len(frame.payload) == 20:
            return {"status": decode_status(frame.payload)}
    if frame.frame_type == TYPE_NACK and len(frame.payload) >= 4:
        command = frame.payload[1] | (frame.payload[2] << 8)
        code = frame.payload[3]
        return {
            "nack": True,
            "command": COMMANDS.get(command, f"0x{command:04X}"),
            "command_code": f"0x{command:04X}",
            "code": f"0x{code:02X}",
            "code_meaning": NACK_CODES.get(code, "unknown"),
        }
    if frame.frame_type == TYPE_STATUS:
        if len(frame.payload) == 20:
            return {"status": decode_status(frame.payload)}
        if len(frame.payload) == 5:
            key = (frame.payload[1], frame.payload[4])
            return {
                "event": SHORT_EVENTS.get(key, "unknown"),
                "event_code": f"0x{frame.payload[4]:02X}",
                "raw": frame.payload.hex(" ").upper(),
            }
    return {"raw": frame.payload.hex(" ").upper()}


def parse_hex(text: str) -> bytes:
    cleaned = text.replace(",", " ").replace("0x", " ").replace("0X", " ")
    return bytes(int(part, 16) for part in cleaned.split())


def parse_encode_spec(spec: str) -> tuple[int, bytes]:
    """Parse name=value specs used by --encode."""
    if "=" not in spec:
        name = spec.strip().lower()
        if name == "query_status":
            return COMMAND_IDS["query_status"], b""
        raise ValueError("use name=value, e.g. power=on or target_humidity=55")
    name, value = spec.split("=", 1)
    name = name.strip().lower()
    value = value.strip().lower()

    if name == "power":
        return COMMAND_IDS["power"], bytes([1 if value in ("1", "on", "true") else 0])
    if name == "target_humidity":
        return COMMAND_IDS["target_humidity"], bytes([0x00, int(value)])
    if name == "night_light":
        return COMMAND_IDS["night_light"], bytes([0x01, int(value)])
    if name == "display":
        return COMMAND_IDS["display"], bytes([0x64 if value in ("1", "on", "true") else 0x00])
    if name == "manual_level":
        return COMMAND_IDS["manual_mode"], bytes([0x00, 0x01, int(value)])
    if name == "stop_at_target":
        return COMMAND_IDS["stop_at_target"], bytes([1 if value in ("1", "on", "true") else 0])
    if name == "timer_logo":
        return COMMAND_IDS["timer_logo"], bytes([1 if value in ("1", "on", "true") else 0])
    if name == "auto_target":
        target = int(value)
        return COMMAND_IDS["auto_mode"], bytes([target, max(0, target - 5), target + 5, 0x09, 0x05, 0x01])
    if name == "sleep_target":
        target = int(value)
        return COMMAND_IDS["sleep_mode"], bytes([target, max(0, target - 5), target + 5, 0x09, 0x05, 0x01])
    if name == "query_status":
        return COMMAND_IDS["query_status"], b""
    raise ValueError(f"unknown encode target: {name}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--hex", help="hex bytes of one frame or a stream")
    group.add_argument("--file", type=Path, help="binary capture to scan")
    group.add_argument("--encode", help="name=value command to encode")
    parser.add_argument("--packet-id", type=int, default=1, help="packet id for --encode")
    parser.add_argument("--json", action="store_true", help="print JSON instead of text")
    args = parser.parse_args()

    if args.encode:
        command, data = parse_encode_spec(args.encode)
        frame = encode_command(command, data, args.packet_id)
        print(frame.hex(" ").upper())
        return 0

    data = parse_hex(args.hex) if args.hex else args.file.read_bytes()
    frames = parse_stream(data)

    if not frames:
        print("No valid A5 frames found", file=sys.stderr)
        return 1

    if args.json:
        print(json.dumps([f.as_dict() for f in frames], indent=2, ensure_ascii=False))
        return 0

    for index, frame in enumerate(frames):
        decoded = decode_payload(frame)
        print(f"Frame {index + 1}: {frame.type_name} id={frame.packet_id} "
              f"payload={len(frame.payload)} bytes")
        print(f"  raw: {frame.raw.hex(' ').upper()}")
        if "status" in decoded:
            status = decoded["status"]
            print(f"  power={status['power']} mode={status['mode']} "
                  f"humidity={status['current_humidity']}% target={status['target_humidity']}% "
                  f"temp={status['temperature_c']}C")
            print(f"  tank_removed={status['tank_removed']} water_empty={status['water_empty']} "
                  f"mist_active={status['mist_active']} display={status['display']} "
                  f"night_light={status['night_light']} error={status['error']}")
        elif "event" in decoded:
            print(f"  event: {decoded['event']}")
        elif "nack" in decoded:
            print(f"  NACK for {decoded['command']} code={decoded['code']} "
                  f"({decoded['code_meaning']})")
        elif "ack" in decoded:
            print(f"  ACK for {decoded['command']}")
        else:
            print(f"  {decoded}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
