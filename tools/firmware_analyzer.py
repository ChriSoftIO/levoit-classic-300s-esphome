#!/usr/bin/env python3
"""Firmware analysis helper for the Levoit Classic 300S ESP32 dump.

Subcommands:
    partitions  Parse the ESP32 partition table at 0x8000.
    extract     Extract every partition to separate files.
    segments    Parse the ESP32 application image header and segments.
    strings     Extract ASCII strings with their virtual addresses.
    l32r        Scan an Xtensa code blob for l32r literal references.

The tool never modifies the input dump.  Extracted proprietary firmware is
analysis material and should not be redistributed.
"""

from __future__ import annotations

import argparse
import json
import re
import struct
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

PARTITION_TABLE_OFFSET = 0x8000
PARTITION_MAGIC = 0x50AA  # bytes AA 50, little-endian
APP_MAGIC = 0xE9


@dataclass
class Partition:
    label: str
    type: int
    subtype: int
    offset: int
    size: int
    flags: int

    @property
    def type_name(self) -> str:
        return {0: "app", 1: "data"}.get(self.type, f"0x{self.type:02X}")

    @property
    def subtype_name(self) -> str:
        if self.type == 0:
            return {0x00: "factory", 0x10: "ota_0", 0x11: "ota_1"}.get(
                self.subtype, f"app/0x{self.subtype:02X}"
            )
        return {
            0x00: "ota",
            0x01: "phy",
            0x02: "nvs",
            0x03: "coredump",
            0x04: "nvs_keys",
            0x05: "efuse",
            0x06: "undefined",
            0x81: "fat",
            0x82: "spiffs",
            0x83: "littlefs",
        }.get(self.subtype, f"data/0x{self.subtype:02X}")

    def as_dict(self) -> dict:
        return {
            "label": self.label,
            "type": self.type_name,
            "subtype": self.subtype_name,
            "offset": f"0x{self.offset:06X}",
            "size": f"0x{self.size:06X}",
            "flags": f"0x{self.flags:02X}",
        }


@dataclass
class Segment:
    load_addr: int
    data: bytes


def parse_partition_table(flash: bytes) -> list[Partition]:
    partitions: list[Partition] = []
    offset = PARTITION_TABLE_OFFSET
    while offset + 32 <= len(flash):
        magic, ptype, subtype, p_offset, p_size = struct.unpack_from(
            "<HBBII", flash, offset
        )
        if magic != PARTITION_MAGIC:
            break
        label = flash[offset + 12 : offset + 28].split(b"\x00", 1)[0].decode(
            "ascii", errors="replace"
        )
        flags = struct.unpack_from("<I", flash, offset + 28)[0]
        partitions.append(Partition(label, ptype, subtype, p_offset, p_size, flags))
        offset += 32
        if label == "md5":
            break
    return partitions


def parse_app_segments(app: bytes) -> tuple[int, list[Segment]]:
    if len(app) < 24 or app[0] != APP_MAGIC:
        raise ValueError("not an ESP32 application image (magic != 0xE9)")
    segment_count = app[1]
    entry = struct.unpack_from("<I", app, 4)[0]
    offset = 24
    segments: list[Segment] = []
    for _ in range(segment_count):
        if offset + 8 > len(app):
            raise ValueError("truncated segment header")
        load_addr, length = struct.unpack_from("<II", app, offset)
        offset += 8
        if offset + length > len(app):
            raise ValueError("truncated segment data")
        segments.append(Segment(load_addr, app[offset : offset + length]))
        offset += length
    return entry, segments


def scan_strings(data: bytes, base: int, min_len: int = 4) -> list[tuple[int, str]]:
    pattern = re.compile(rb"[\x20-\x7e]{%d,}" % min_len)
    return [(base + match.start(), match.group().decode("ascii"))
            for match in pattern.finditer(data)]


def scan_l32r(data: bytes, base: int) -> list[tuple[int, int]]:
    """Scan a linear Xtensa blob for l32r instructions and return (pc, literal)."""
    hits: list[tuple[int, int]] = []
    pc = 0
    while pc + 3 <= len(data):
        b0, b1, b2 = data[pc], data[pc + 1], data[pc + 2]
        if (b0 & 0x0F) == 0x01:
            imm = b1 | (b2 << 8)
            if imm & 0x8000:
                imm -= 0x10000
            target = (((pc + base + 3) & ~3) + (imm << 2)) & 0xFFFFFFFF
            hits.append((base + pc, target))
        # Xtensa instruction length: low nibble >= 8 means 16-bit, else 24-bit.
        pc += 2 if (b0 & 0x0F) >= 0x08 else 3
    return hits


def cmd_partitions(args: argparse.Namespace) -> int:
    flash = args.dump.read_bytes()
    partitions = parse_partition_table(flash)
    if args.json:
        print(json.dumps([p.as_dict() for p in partitions], indent=2))
    else:
        print(f"Dump: {args.dump} ({len(flash)} bytes)")
        print(f"{'Label':<12} {'Type':<8} {'Subtype':<12} {'Offset':<10} {'Size':<10} Flags")
        for p in partitions:
            print(f"{p.label:<12} {p.type_name:<8} {p.subtype_name:<12} "
                  f"0x{p.offset:06X}   0x{p.size:06X}   0x{p.flags:02X}")
    return 0


def cmd_extract(args: argparse.Namespace) -> int:
    flash = args.dump.read_bytes()
    partitions = parse_partition_table(flash)
    args.output.mkdir(parents=True, exist_ok=True)
    for p in partitions:
        if p.label == "md5":
            continue
        chunk = flash[p.offset : p.offset + p.size]
        path = args.output / f"{p.label}.bin"
        path.write_bytes(chunk)
        print(f"{path}  {len(chunk)} bytes")
    return 0


def cmd_segments(args: argparse.Namespace) -> int:
    app = args.app.read_bytes()
    entry, segments = parse_app_segments(app)
    print(f"App: {args.app} ({len(app)} bytes)")
    print(f"Entry point: 0x{entry:08X}")
    print(f"Segments: {len(segments)}")
    for index, segment in enumerate(segments):
        print(f"  [{index}] load=0x{segment.load_addr:08X} size=0x{len(segment.data):X}")
    return 0


def cmd_strings(args: argparse.Namespace) -> int:
    data = args.binary.read_bytes()
    base = int(args.base, 0) if args.base else 0
    for address, text in scan_strings(data, base, args.min_len):
        print(f"{address:08X}  {text}")
    return 0


def cmd_l32r(args: argparse.Namespace) -> int:
    data = args.binary.read_bytes()
    base = int(args.base, 0)
    for pc, target in scan_l32r(data, base):
        print(f"{pc:08X} -> 0x{target:08X}")
    return 0


def cmd_disasm(args: argparse.Namespace) -> int:
    objdump = args.objdump
    command = [
        objdump,
        "-D",
        "-b",
        "binary",
        "-m",
        "xtensa",
        f"--adjust-vma=0x{int(args.base, 0):X}",
        str(args.binary),
    ]
    if args.start or args.stop:
        start = int(args.start, 0) if args.start else 0
        stop = int(args.stop, 0) if args.stop else 0
        command[1:1] = ["--start-address", str(start), "--stop-address", str(stop)]
    subprocess.run(command, check=False)
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)

    p = sub.add_parser("partitions", help="parse the partition table")
    p.add_argument("dump", type=Path)
    p.add_argument("--json", action="store_true")
    p.set_defaults(func=cmd_partitions)

    p = sub.add_parser("extract", help="extract partitions")
    p.add_argument("dump", type=Path)
    p.add_argument("output", type=Path)
    p.set_defaults(func=cmd_extract)

    p = sub.add_parser("segments", help="parse an application image")
    p.add_argument("app", type=Path)
    p.set_defaults(func=cmd_segments)

    p = sub.add_parser("strings", help="extract ASCII strings")
    p.add_argument("binary", type=Path)
    p.add_argument("--base", default="0", help="virtual address of the first byte")
    p.add_argument("--min-len", type=int, default=4)
    p.set_defaults(func=cmd_strings)

    p = sub.add_parser("l32r", help="scan for l32r literal references")
    p.add_argument("binary", type=Path)
    p.add_argument("--base", required=True, help="virtual address of the first byte")
    p.set_defaults(func=cmd_l32r)

    p = sub.add_parser("disasm", help="disassemble with the ESP32 objdump")
    p.add_argument("binary", type=Path)
    p.add_argument("--base", required=True)
    p.add_argument("--start", default=None)
    p.add_argument("--stop", default=None)
    p.add_argument(
        "--objdump",
        default="/opt/xtensa-esp-elf/bin/xtensa-esp-elf-objdump",
    )
    p.set_defaults(func=cmd_disasm)

    return parser


def main() -> int:
    parser = build_parser()
    args = parser.parse_args()
    return args.func(args)


if __name__ == "__main__":
    raise SystemExit(main())
