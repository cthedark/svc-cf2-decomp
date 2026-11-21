"""Shared helpers for the extraction tools: ROM/IPS loading, address maps, PNG output.

Python 3 stdlib only (Pillow is used for PNG output when present, else a zlib writer).
"""
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CART_BASE = 0x200000
WORK = ROOT / "work"


def first(pattern):
    hits = sorted(ROOT.glob(pattern))
    return hits[0] if hits else None


def load_rom(path=None):
    p = Path(path) if path else first("rom/*.ngc")
    if not p:
        sys.exit("no ROM in rom/")
    return p.read_bytes()


def parse_ips(data):
    if data[:5] != b"PATCH":
        raise ValueError("not an IPS file")
    pos, records = 5, []
    while data[pos:pos + 3] != b"EOF":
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
    return records


def load_patched(rom, ips_path=None):
    p = Path(ips_path) if ips_path else first("english-patch-ips/*.ips")
    if not p:
        return None
    out = bytearray(rom)
    for off, payload in parse_ips(p.read_bytes()):
        out[off:off + len(payload)] = payload
    return bytes(out)


def u16(b, o):
    return struct.unpack_from("<H", b, o)[0]


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def is_rom_ptr(v, size=0x200000):
    return CART_BASE <= v < CART_BASE + size


# ---------- graphics ----------

GRAY = [(255, 255, 255), (170, 170, 170), (85, 85, 85), (0, 0, 0)]


def decode_tile_2bpp(b, o):
    """NGPC 2bpp tile: 8 rows, each a little-endian u16; pixel 0 (leftmost) is bits 15-14."""
    px = []
    for r in range(8):
        w = b[o + 2 * r] | (b[o + 2 * r + 1] << 8)
        px.append([(w >> (14 - 2 * c)) & 3 for c in range(8)])
    return px


def decode_tile_1bpp(b, o, msb_left=True):
    px = []
    for r in range(8):
        v = b[o + r]
        px.append([((v >> (7 - c)) & 1) if msb_left else ((v >> c) & 1) for c in range(8)])
    return px


def write_png(path, width, height, rgb_rows):
    """rgb_rows: list of height rows, each a bytes/bytearray of width*3."""
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    try:
        from PIL import Image
        img = Image.frombytes("RGB", (width, height), b"".join(bytes(r) for r in rgb_rows))
        img.save(path)
        return
    except ImportError:
        pass
    raw = b"".join(b"\x00" + bytes(r) for r in rgb_rows)

    def chunk(t, d):
        c = t + d
        return struct.pack(">I", len(d)) + c + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    path.write_bytes(png)


def render_tiles(path, tiles, cols=16, scale=2, pal=GRAY, gap=0):
    """tiles: list of 8x8 index grids (or None for blank). Writes a PNG sheet."""
    rows = (len(tiles) + cols - 1) // cols
    cell = 8 + gap
    w, h = cols * cell * scale, rows * cell * scale
    img = [bytearray([255, 0, 255]) * w for _ in range(h)]
    for i, t in enumerate(tiles):
        tx, ty = (i % cols) * cell, (i // cols) * cell
        for y in range(8):
            for x in range(8):
                c = pal[t[y][x]] if t else (255, 0, 255)
                for sy in range(scale):
                    row = img[(ty + y) * scale + sy]
                    for sx in range(scale):
                        p = ((tx + x) * scale + sx) * 3
                        row[p:p + 3] = bytes(c)
    write_png(path, w, h, img)


def render_bitmap(path, pixels, pal=GRAY, scale=1):
    """pixels: list of rows of palette indices."""
    h, w = len(pixels), len(pixels[0])
    rows = []
    for r in pixels:
        line = bytearray()
        for v in r:
            line += bytes(pal[v]) * scale
        for _ in range(scale):
            rows.append(line)
    write_png(path, w * scale, h * scale, rows)
