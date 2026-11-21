#!/usr/bin/env python3
"""Check the ROM against the known release, print its header, and map the IPS patch.

Usage: tools/rominfo.py [rom] [ips]
Reads only; writes nothing.
"""
import hashlib
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXPECTED_SHA1 = "2c4fc8594f8ba2bf39e62fe8bcb79fc2df5a83b6"
CART_BASE = 0x200000  # cartridge ROM is mapped at 0x200000 in the CPU address space


def first(pattern):
    hits = sorted(ROOT.glob(pattern))
    return hits[0] if hits else None


def header(rom):
    copyright_ = rom[0x00:0x1C].decode("ascii", "replace")
    start_pc, = struct.unpack_from("<I", rom, 0x1C)
    soft_id, = struct.unpack_from("<H", rom, 0x20)
    version = rom[0x22]
    system = rom[0x23]
    title = rom[0x24:0x30].decode("ascii", "replace")
    print(f"  copyright : {copyright_!r}")
    print(f"  start PC  : 0x{start_pc:06X} (ROM offset 0x{start_pc - CART_BASE:06X})")
    print(f"  software  : id 0x{soft_id:04X}, version {version}")
    print(f"  system    : 0x{system:02X} ({'color' if system == 0x10 else 'mono'})")
    print(f"  title     : {title!r}")


def parse_ips(data):
    if data[:5] != b"PATCH":
        raise ValueError("not an IPS file")
    pos, records = 5, []
    while True:
        if data[pos:pos + 3] == b"EOF":
            pos += 3
            break
        off = int.from_bytes(data[pos:pos + 3], "big")
        size = int.from_bytes(data[pos + 3:pos + 5], "big")
        pos += 5
        if size == 0:
            count = int.from_bytes(data[pos:pos + 2], "big")
            payload = bytes([data[pos + 2]]) * count
            pos += 3
        else:
            payload = data[pos:pos + size]
            pos += size
        records.append((off, payload))
    truncate = int.from_bytes(data[pos:pos + 3], "big") if len(data) >= pos + 3 else None
    return records, truncate


def merge(records):
    spans = sorted((o, o + len(p)) for o, p in records)
    out = []
    for a, b in spans:
        if out and a <= out[-1][1] + 16:  # join spans separated by < 16 unchanged bytes
            out[-1][1] = max(out[-1][1], b)
        else:
            out.append([a, b])
    return out


def main():
    rom_path = Path(sys.argv[1]) if len(sys.argv) > 1 else first("rom/*.ngc")
    ips_path = Path(sys.argv[2]) if len(sys.argv) > 2 else first("english-patch-ips/*.ips")
    rom = rom_path.read_bytes()
    sha1 = hashlib.sha1(rom).hexdigest()
    print(f"ROM {rom_path.name}")
    print(f"  size      : {len(rom)} bytes")
    print(f"  crc32     : {zlib.crc32(rom) & 0xFFFFFFFF:08X}")
    print(f"  md5       : {hashlib.md5(rom).hexdigest()}")
    print(f"  sha1      : {sha1} ({'MATCHES known release' if sha1 == EXPECTED_SHA1 else 'DOES NOT MATCH'})")
    header(rom)

    if not ips_path:
        return
    records, truncate = parse_ips(ips_path.read_bytes())
    changed = sum(sum(1 for i, b in enumerate(p) if o + i >= len(rom) or rom[o + i] != b)
                  for o, p in records)
    end = max(o + len(p) for o, p in records)
    print(f"\nIPS {ips_path.name}")
    print(f"  records   : {len(records)}, bytes written {sum(len(p) for _, p in records)}, actually changed {changed}")
    print(f"  highest   : 0x{end:06X} ({'grows the ROM' if end > len(rom) else 'within ROM size'})")
    if truncate is not None:
        print(f"  truncate  : 0x{truncate:06X}")
    print("  changed regions (ROM offset, CPU address, length):")
    for a, b in merge(records):
        print(f"    0x{a:06X}-0x{b - 1:06X}  cpu 0x{a + CART_BASE:06X}  {b - a:6d} bytes")


if __name__ == "__main__":
    main()
