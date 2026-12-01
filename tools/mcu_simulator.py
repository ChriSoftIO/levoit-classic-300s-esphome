#!/usr/bin/env python3
"""Software simulator of the SinOne SC92F84A MCU in the Levoit Classic 300S.

The simulator speaks the A5 UART protocol and models the subset of the
appliance state that the ESP32 replacement firmware can observe.  It is a
test aid, not a cycle-accurate emulator: it exists so the frame encoder,
decoder and state machine can be exercised without the physical humidifier.

Usage:
    python3 mcu_simulator.py --selftest
    python3 mcu_simulator.py --script "query_status;power=on;target_humidity=55"
    python3 mcu_simulator.py --tcp-port 8765
    python3 mcu_simulator.py --pty
"""

from __future__ import annotations

import argparse
import os
import pty
import select
import socket
import sys
import time
from dataclasses import dataclass, field

from protocol_decoder import (
    COMMAND_IDS,
    MAX_PAYLOAD,
    TYPE_COMMAND,
    TYPE_NACK,
    TYPE_REPLY,
    TYPE_STATUS,
    encode_command,
    encode_frame,
    parse_stream,
)

ACK_CODE_OK = 0x00
NACK_UNSUPPORTED = 0x34
NACK_INTERLOCK = 0x14


@dataclass
class MCUState:
    power: bool = False
    mode: int = 0  # 0=AUTO, 1=MANUAL, 2=SLEEP
    target_humidity: int = 45
    current_humidity: int = 52
    temperature: int = 21
    manual_level: int = 5
    output_level: int = 0
    night_light: int = 0
    display: bool = True
    stop_at_target: bool = False
    target_stop_active: bool = False
    tank_removed: bool = False
    water_empty: bool = False
    mist_active: bool = False
    timer_logo: bool = False
    error: int = 0

    def status_payload(self, query_reply: bool = False) -> bytes:
        """Build the 20-byte status object."""
        values = [
            0x01,
            0x84 if query_reply else 0x85,
            0x40,
            0x00,
            0x0D,
            0x00,
            0x01,
            int(self.power),
            int(self.tank_removed),
            int(self.water_empty),
            int(self.target_stop_active),
            0x64 if self.display else 0x00,
            int(self.mist_active),
            self.target_humidity & 0xFF,
            self.current_humidity & 0xFF,
            self.temperature & 0xFF,
            self.mode & 0xFF,
            self.output_level & 0xFF,
            self.night_light & 0xFF,
            self.error & 0xFF,
        ]
        assert len(values) == 20
        return bytes(values)


class A5MCUSimulator:
    """Frame-level model of the humidifier MCU."""

    def __init__(self, state: MCUState | None = None) -> None:
        self.state = state or MCUState()
        self.rx_frames = 0
        self.tx_frames = 0
        self.last_command: int | None = None
        self.log: list[str] = []

    # ---- frame builders -------------------------------------------------
    def ack(self, packet_id: int, command: int) -> bytes:
        payload = bytes([0x01, command & 0xFF, (command >> 8) & 0xFF, ACK_CODE_OK])
        self.tx_frames += 1
        return encode_frame(TYPE_REPLY, packet_id, payload)

    def nack(self, packet_id: int, command: int, code: int) -> bytes:
        payload = bytes([0x01, command & 0xFF, (command >> 8) & 0xFF, code & 0xFF])
        self.tx_frames += 1
        return encode_frame(TYPE_NACK, packet_id, payload)

    def status_frame(self, packet_id: int = 0, query_reply: bool = False) -> bytes:
        self.tx_frames += 1
        frame_type = TYPE_REPLY if query_reply else TYPE_STATUS
        return encode_frame(frame_type, packet_id, self.state.status_payload(query_reply))

    def short_event(self, button: int, event: int) -> bytes:
        self.tx_frames += 1
        return encode_frame(TYPE_STATUS, 0, bytes([0x01, button, 0xD1, 0x00, event]))

    # ---- command handling ----------------------------------------------
    def handle_command(self, frame_type: int, packet_id: int, payload: bytes) -> bytes:
        if frame_type != TYPE_COMMAND or len(payload) < 4 or payload[0] != 0x01:
            return b""

        command = payload[1] | (payload[2] << 8)
        data = payload[4:]
        self.last_command = command
        self.log.append(f"command 0x{command:04X} data={data.hex(' ').upper()}")

        if command == 0xA000 and len(data) >= 1:
            turn_on = bool(data[0])
            if turn_on and (self.state.water_empty or self.state.tank_removed):
                return self.nack(packet_id, command, NACK_INTERLOCK)
            self.state.power = turn_on
            if not turn_on:
                self.state.mist_active = False
                self.state.target_stop_active = False
            return self.ack(packet_id, command)

        if command == 0xA2E8 and len(data) >= 2:
            target = data[1]
            if not 30 <= target <= 80:
                return self.nack(packet_id, command, NACK_UNSUPPORTED)
            self.state.target_humidity = target
            return self.ack(packet_id, command)

        if command == 0xA003 and len(data) >= 2:
            level = data[1]
            if level > 100:
                return self.nack(packet_id, command, NACK_UNSUPPORTED)
            self.state.night_light = level
            return self.ack(packet_id, command)

        if command == 0xA105 and len(data) >= 1:
            if data[0] not in (0x00, 0x64):
                return self.nack(packet_id, command, NACK_UNSUPPORTED)
            self.state.display = data[0] == 0x64
            return self.ack(packet_id, command)

        if command == 0xA260 and len(data) >= 3:
            level = data[2]
            if not 1 <= level <= 9:
                return self.nack(packet_id, command, NACK_UNSUPPORTED)
            if self.state.water_empty or self.state.tank_removed:
                return self.nack(packet_id, command, NACK_INTERLOCK)
            self.state.mode = 1
            self.state.manual_level = level
            self.state.output_level = level
            self.state.mist_active = self.state.power
            return self.ack(packet_id, command)

        if command in (0x4080, 0x4082) and len(data) >= 6:
            target = data[0]
            if not 30 <= target <= 80:
                return self.nack(packet_id, command, NACK_UNSUPPORTED)
            if self.state.water_empty or self.state.tank_removed:
                return self.nack(packet_id, command, NACK_INTERLOCK)
            self.state.mode = 0 if command == 0x4080 else 2
            self.state.target_humidity = target
            self.state.output_level = 0
            self.state.mist_active = self.state.power
            return self.ack(packet_id, command)

        if command == 0xA5E5 and len(data) >= 1:
            self.state.stop_at_target = bool(data[0])
            self.state.target_stop_active = self.state.stop_at_target and self.state.mist_active
            return self.ack(packet_id, command)

        if command == 0xA26A and len(data) >= 1:
            self.state.timer_logo = bool(data[0])
            return self.ack(packet_id, command)

        if command == 0xA129:
            return self.ack(packet_id, command)

        if command == 0x4084:
            return self.status_frame(packet_id, query_reply=True)

        return self.nack(packet_id, command, NACK_UNSUPPORTED)

    def feed(self, data: bytes) -> bytes:
        """Feed received bytes and return the bytes the MCU would transmit."""
        responses = bytearray()
        for frame in parse_stream(data):
            self.rx_frames += 1
            responses += self.handle_command(frame.frame_type, frame.packet_id, frame.payload)
        return bytes(responses)

    # ---- time-based behaviour ------------------------------------------
    def tick(self, seconds: float = 1.0) -> None:
        """Advance the simple humidity/water model by the given time."""
        if self.state.water_empty or self.state.tank_removed:
            self.state.mist_active = False
            self.state.error = 1
            return

        self.state.error = 0
        if not self.state.power:
            self.state.mist_active = False
            return

        self.state.mist_active = True
        if self.state.mode == 1:
            self.state.output_level = self.state.manual_level
        else:
            self.state.output_level = 0

        # Very rough model: move 1 % per 10 s towards the target band.
        step = max(1, int(seconds / 10))
        if self.state.current_humidity < self.state.target_humidity:
            self.state.current_humidity = min(
                self.state.target_humidity, self.state.current_humidity + step
            )
        elif self.state.current_humidity > self.state.target_humidity + 5:
            self.state.current_humidity = max(
                self.state.target_humidity, self.state.current_humidity - step
            )

        if self.state.stop_at_target and self.state.current_humidity >= self.state.target_humidity:
            self.state.target_stop_active = True
            self.state.power = False
            self.state.mist_active = False


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------


def run_script(spec: str, state: MCUState | None = None) -> None:
    simulator = A5MCUSimulator(state)
    packet_id = 1
    for item in spec.split(";"):
        item = item.strip()
        if not item:
            continue
        if "=" in item:
            name, value = item.split("=", 1)
            if name == "power":
                data = bytes([1 if value.lower() in ("1", "on", "true") else 0])
                command = COMMAND_IDS["power"]
            elif name == "target_humidity":
                data = bytes([0x00, int(value)])
                command = COMMAND_IDS["target_humidity"]
            elif name == "night_light":
                data = bytes([0x01, int(value)])
                command = COMMAND_IDS["night_light"]
            elif name == "display":
                data = bytes([0x64 if value.lower() in ("1", "on", "true") else 0])
                command = COMMAND_IDS["display"]
            elif name == "manual_level":
                data = bytes([0x00, 0x01, int(value)])
                command = COMMAND_IDS["manual_mode"]
            elif name == "auto_target":
                target = int(value)
                data = bytes([target, max(0, target - 5), target + 5, 0x09, 0x05, 0x01])
                command = COMMAND_IDS["auto_mode"]
            elif name == "sleep_target":
                target = int(value)
                data = bytes([target, max(0, target - 5), target + 5, 0x09, 0x05, 0x01])
                command = COMMAND_IDS["sleep_mode"]
            elif name == "stop_at_target":
                data = bytes([1 if value.lower() in ("1", "on", "true") else 0])
                command = COMMAND_IDS["stop_at_target"]
            else:
                raise ValueError(f"unknown command {name}")
        elif item == "query_status":
            command, data = COMMAND_IDS["query_status"], b""
        else:
            raise ValueError(f"unknown script item {item}")

        request = encode_command(command, data, packet_id)
        response = simulator.feed(request)
        print(f"> {request.hex(' ').upper()}")
        print(f"< {response.hex(' ').upper()}")
        packet_id = (packet_id + 1) & 0xFF


def run_tcp(port: int, state: MCUState | None = None) -> None:
    simulator = A5MCUSimulator(state)
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as server:
        server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        server.bind(("127.0.0.1", port))
        server.listen(1)
        print(f"A5 MCU simulator listening on 127.0.0.1:{port}", flush=True)
        while True:
            conn, addr = server.accept()
            print(f"Connection from {addr}", flush=True)
            with conn:
                while True:
                    data = conn.recv(4096)
                    if not data:
                        break
                    response = simulator.feed(data)
                    if response:
                        conn.sendall(response)
            simulator = A5MCUSimulator(state)


def run_pty(state: MCUState | None = None) -> None:
    simulator = A5MCUSimulator(state)
    master, slave = pty.openpty()
    print(f"PTY ready: {os.ttyname(slave)}", flush=True)
    try:
        while True:
            ready, _, _ = select.select([master], [], [], 1.0)
            if ready:
                data = os.read(master, 4096)
                if not data:
                    break
                response = simulator.feed(data)
                if response:
                    os.write(master, response)
            simulator.tick(1.0)
    finally:
        os.close(master)
        os.close(slave)


def run_selftest() -> None:
    simulator = A5MCUSimulator()
    print("Initial status:")
    print(" ", simulator.status_frame().hex(" ").upper())

    sequence = [
        ("query_status", b"", COMMAND_IDS["query_status"]),
        ("power=on", bytes([1]), COMMAND_IDS["power"]),
        ("target_humidity=55", bytes([0x00, 55]), COMMAND_IDS["target_humidity"]),
        ("night_light=50", bytes([0x01, 50]), COMMAND_IDS["night_light"]),
        ("display=on", bytes([0x64]), COMMAND_IDS["display"]),
        ("manual_level=7", bytes([0x00, 0x01, 7]), COMMAND_IDS["manual_mode"]),
        ("query_status", b"", COMMAND_IDS["query_status"]),
    ]

    for index, (label, data, command) in enumerate(sequence, start=1):
        request = encode_command(command, data, index)
        response = simulator.feed(request)
        print(f"\n{label}:")
        print("  >", request.hex(" ").upper())
        print("  <", response.hex(" ").upper())

    print("\nShort button events:")
    for button, event in ((0x02, 0x02), (0x02, 0x03), (0x03, 0x04)):
        print(f"  {button}/{event}: {simulator.short_event(button, event).hex(' ').upper()}")

    print("\nFinal state:", simulator.state)
    print(f"RX frames: {simulator.rx_frames}, TX frames: {simulator.tx_frames}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--selftest", action="store_true", help="run the built-in sequence")
    group.add_argument("--script", help="semicolon-separated command sequence")
    group.add_argument("--tcp-port", type=int, help="run a TCP server on this port")
    group.add_argument("--pty", action="store_true", help="create a pseudo-terminal")
    parser.add_argument("--water-empty", action="store_true", help="start with the water tank empty")
    parser.add_argument("--tank-removed", action="store_true", help="start with the tank removed")
    args = parser.parse_args()

    state = MCUState(water_empty=args.water_empty, tank_removed=args.tank_removed)

    if args.selftest:
        run_selftest()
    elif args.script:
        run_script(args.script, state)
    elif args.tcp_port:
        run_tcp(args.tcp_port, state)
    elif args.pty:
        run_pty(state)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
