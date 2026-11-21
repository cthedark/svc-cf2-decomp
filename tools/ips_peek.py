#!/usr/bin/env python3
"""Show original vs patched bytes for a ROM range.

Usage: tools/ips_peek.py START LEN [rom] [ips]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from rominfo import ROOT, first, parse_ips  # noqa: E402


def apply(rom, records):
    out = bytearray(rom)
    for off, payload in records:
        if off + len(payload) > len(out):
            out.extend(b"\xff" * (off + len(payload) - len(out)))
        out[off:off + len(payload)] = payload
    return bytes(out)


def dump(label, data, start):
    print(label)
    for i in range(0, len(data), 16):
        row = data[i:i + 16]
        text = "".join(chr(b) if 0x20 <= b < 0x7F else "." for b in row)
        print(f"  {start + i:06X}  {row.hex(' '):<47}  {text}")


def main():
    start, length = int(sys.argv[1], 0), int(sys.argv[2], 0)
    rom_path = Path(sys.argv[3]) if len(sys.argv) > 3 else first("rom/*.ngc")
    ips_path = Path(sys.argv[4]) if len(sys.argv) > 4 else first("english-patch-ips/*.ips")
    rom = rom_path.read_bytes()
    records, _ = parse_ips(ips_path.read_bytes())
    patched = apply(rom, records)
    dump("original", rom[start:start + length], start)
    dump("patched", patched[start:start + length], start)


if __name__ == "__main__":
    main()
