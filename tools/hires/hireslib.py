"""Shared code for the hi-res asset pipeline (tools/hires/; docs/upscale.md, "Asset pipeline").

A *picture* is a whole piece of art the ROM describes as a cell map: a card picture, a
story background, a portrait, a face, the card back, or an inventory item
(tools/gfx/text_graphics.json). It has one or more *layers* (the hardware planes or the
sprites it is drawn on), each a grid of *cells*; a cell is one 8x8 tile drawn with one
4-colour palette and optional flips. Layers are kept apart: the K2GE composes them.

On disk (work/hires/export/pictures/<id>/, never committed: it is the game's own art):
  picture.json   {format "cf2-hires-picture/1", id, kind, width, height (pixels),
                  layers: [{name, plane, cells: [{x, y, key, tile, pal, colors, hflip,
                  vflip, edit}]}], ...}. x, y = pixel position of the cell in the
                  picture; key = FNV-1a 64 of the tile's 16 bytes (hex); tile = the 16
                  bytes (hex); pal = the game's palette number or null; colors = the 4
                  12-bit colours; edit = false for cells the picture does not own (the
                  inventory's locked cells, one-colour tiles).
  <layer>.png    RGBA, colour 0 transparent.
"""
import json
import re
import struct
import sys
import zlib
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "gfx"))
sys.path.insert(0, str(HERE.parent / "extract"))
from gfxlib import (BG_DIR, BG_PAL, OBJ_PAL, PAL_BANK, WORK, decode_tile, load_rom, rgb12,  # noqa: E402,F401
                    rom_palette, tile_key, u16, u32)

OUT = WORK / "hires"
TRANSPARENT = 0x1000          # "colour" of index 0 in colour images (outside the 12-bit range)


def khex(k):
    return "%016x" % k


def pal_hash(colors):
    """Palette hash of a 4-colour palette, for RGBA detail art: FNV-1a 64 over colours 1-3
    as little-endian u16 (bits 0-11). Colour 0 is left out: it is transparent on planes
    and sprites. (Proposed in docs/upscale.md, Asset pipeline.)"""
    h = 0xCBF29CE484222325
    for c in colors[1:4]:
        for b in ((c & 0xFF), (c >> 8) & 0x0F):
            h ^= b
            h = (h * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def is_uniform(b16):
    return bytes(b16).count(b16[0]) == 16


def tile_px(b16, hflip=False, vflip=False):
    t = np.array(decode_tile(bytes(b16)), dtype=np.uint8)
    if vflip:
        t = t[::-1]
    if hflip:
        t = t[:, ::-1]
    return t


# ---------------------------------------------------------------- picture files

class Picture:
    def __init__(self, pid, kind, width, height, **meta):
        self.id, self.kind, self.width, self.height = pid, kind, width, height
        self.meta = meta
        self.layers = []          # [{name, plane, cells}]

    def layer(self, name, plane):
        lay = dict(name=name, plane=plane, cells=[])
        self.layers.append(lay)
        return lay

    @staticmethod
    def cell(x, y, b16, pal, colors, hflip=False, vflip=False, edit=True, **extra):
        c = dict(x=x, y=y, key=khex(tile_key(bytes(b16))), tile=bytes(b16).hex(), pal=pal,
                 colors=[int(v) & 0x0FFF for v in colors], hflip=bool(hflip), vflip=bool(vflip),
                 edit=bool(edit and not is_uniform(bytes(b16))))
        c.update(extra)
        return c

    def to_json(self):
        return dict(format="cf2-hires-picture/1", id=self.id, kind=self.kind, width=self.width,
                    height=self.height, layers=self.layers, **self.meta)

    @classmethod
    def from_json(cls, d):
        p = cls(d["id"], d["kind"], d["width"], d["height"],
                **{k: v for k, v in d.items() if k not in ("format", "id", "kind", "width", "height", "layers")})
        p.layers = d["layers"]
        return p

    def save(self, root):
        d = Path(root) / self.id
        d.mkdir(parents=True, exist_ok=True)
        (d / "picture.json").write_text(json.dumps(self.to_json(), separators=(",", ":")))
        for lay in self.layers:
            rgba_image(colour_image(self, lay)).save(d / ("%s.png" % lay["name"]))
        composed(self).save(d / "composed.png")
        return d


LAYER_ORDER = {"back": 0, "bg": 0, "p2": 1, "front": 2, "p1": 2, "spr": 3}


def composed(pic, images=None, scale=1):
    """The layers drawn back to front over the picture's background colour (black when
    unknown); `images` = {layer name: RGBA image} to compose other art the same way."""
    bgc = pic.meta.get("background")
    base = Image.new("RGBA", (pic.width * scale, pic.height * scale),
                     tuple(rgb12(bgc if bgc is not None else 0)) + (255,))
    for lay in sorted(pic.layers, key=lambda l: LAYER_ORDER.get(l["name"], 1)):
        im = images[lay["name"]] if images else rgba_image(colour_image(pic, lay))
        base.alpha_composite(im)
    return base


def load_pictures(root, only=None):
    out = []
    for pj in sorted(Path(root).glob("*/picture.json")):
        d = json.loads(pj.read_text())
        if only and not any(d["id"] == o or d["id"].startswith(o + ".") or d["kind"] == o for o in only):
            continue
        out.append(Picture.from_json(d))
    return out


# ---------------------------------------------------------------- images

def index_image(pic, lay):
    """(H, W) uint8 colour indices of one layer (0 where no cell)."""
    img = np.zeros((pic.height, pic.width), dtype=np.uint8)
    for c in lay["cells"]:
        t = tile_px(bytes.fromhex(c["tile"]), c["hflip"], c["vflip"])
        x, y = c["x"], c["y"]
        h, w = min(8, pic.height - y), min(8, pic.width - x)
        if h > 0 and w > 0:
            sub = img[y:y + h, x:x + w]
            m = t[:h, :w] != 0          # colour 0 shows what is under it (overlapping sprites)
            sub[m] = t[:h, :w][m]
    return img


def colour_image(pic, lay):
    """(H, W) int32 'colour ids': the 12-bit colour each pixel shows, TRANSPARENT for
    colour 0 or no cell. Filters compare these, so equal colours from different palettes
    count as equal, as they look on screen."""
    img = np.full((pic.height, pic.width), TRANSPARENT, dtype=np.int32)
    for c in lay["cells"]:
        t = tile_px(bytes.fromhex(c["tile"]), c["hflip"], c["vflip"])
        cols = np.array([TRANSPARENT] + [v & 0x0FFF for v in c["colors"][1:]], dtype=np.int32)
        x, y = c["x"], c["y"]
        h, w = min(8, pic.height - y), min(8, pic.width - x)
        if h > 0 and w > 0:
            sub = img[y:y + h, x:x + w]
            m = t[:h, :w] != 0
            sub[m] = cols[t[:h, :w]][m]
    return img


def rgb_of(cid):
    """Colour ids -> (..., 3) uint8 RGB (TRANSPARENT -> black)."""
    cid = np.asarray(cid)
    r = (cid & 15) * 17
    g = ((cid >> 4) & 15) * 17
    b = ((cid >> 8) & 15) * 17
    out = np.stack([r, g, b], axis=-1).astype(np.uint8)
    out[cid == TRANSPARENT] = 0
    return out


def rgba_image(cid):
    a = np.where(np.asarray(cid) == TRANSPARENT, 0, 255).astype(np.uint8)
    return Image.fromarray(np.dstack([rgb_of(cid), a]), "RGBA")


KEY_CANDIDATES = [(255, 0, 255), (0, 255, 0), (0, 255, 255), (255, 255, 0), (0, 0, 255), (255, 0, 0),
                  (255, 128, 0), (128, 0, 255)]


def key_colour(cids):
    """The candidate key colour farthest from every colour the picture uses."""
    used = np.unique(np.concatenate([np.ravel(c) for c in cids]))
    used = rgb_of(used[used != TRANSPARENT]).astype(np.int32)
    if not len(used):
        return KEY_CANDIDATES[0]
    best = max(KEY_CANDIDATES, key=lambda k: np.min(np.sum((used - np.array(k)) ** 2, axis=1)))
    return best


def composed_rgb(cid, key):
    """RGB uint8 image with colour 0 drawn in the key colour (the upscaler's input)."""
    rgb = rgb_of(cid)
    rgb[np.asarray(cid) == TRANSPARENT] = key
    return rgb


# ---------------------------------------------------------------- built-in filters
# Our own implementations of public pixel-art algorithms (MIT, like the rest of the
# project). Scale2x / Scale3x: the rules published by Andrea Mazzoleni (scale2x.it),
# written here from the rule description; Scale2x equals EPX. Inputs are colour-id
# images; edges repeat the border pixel. These match no particular renderer filter
# bit for bit (the renderer's run on whole screens; ours on one picture layer).

def _pad(a):
    return np.pad(a, 1, mode="edge")


def nearest(a, n):
    return np.repeat(np.repeat(a, n, axis=0), n, axis=1)


def scale2x(a):
    p = _pad(a)
    A, B, C, D, E, F, G, H, I = (p[y:y + a.shape[0], x:x + a.shape[1]] for y in range(3) for x in range(3))
    # neighbours: up B, left D, right F, down H
    e0 = np.where((D == B) & (B != F) & (D != H), D, E)
    e1 = np.where((B == F) & (B != D) & (F != H), F, E)
    e2 = np.where((D == H) & (D != B) & (H != F), D, E)
    e3 = np.where((H == F) & (D != H) & (B != F), F, E)
    out = np.empty((a.shape[0] * 2, a.shape[1] * 2), dtype=a.dtype)
    out[0::2, 0::2], out[0::2, 1::2], out[1::2, 0::2], out[1::2, 1::2] = e0, e1, e2, e3
    return out


def scale3x(a):
    p = _pad(a)
    A, B, C, D, E, F, G, H, I = (p[y:y + a.shape[0], x:x + a.shape[1]] for y in range(3) for x in range(3))
    c1 = (D == B) & (B != F) & (D != H)
    c2 = (B == F) & (B != D) & (F != H)
    c3 = (D == H) & (D != B) & (H != F)
    c4 = (H == F) & (D != H) & (B != F)
    out = np.empty((a.shape[0] * 3, a.shape[1] * 3), dtype=a.dtype)
    out[0::3, 0::3] = np.where(c1, D, E)
    out[0::3, 1::3] = np.where((c1 & (E != C)) | (c2 & (E != A)), B, E)
    out[0::3, 2::3] = np.where(c2, F, E)
    out[1::3, 0::3] = np.where((c1 & (E != G)) | (c3 & (E != A)), D, E)
    out[1::3, 1::3] = E
    out[1::3, 2::3] = np.where((c2 & (E != I)) | (c4 & (E != C)), F, E)
    out[2::3, 0::3] = np.where(c3, D, E)
    out[2::3, 1::3] = np.where((c3 & (E != I)) | (c4 & (E != G)), H, E)
    out[2::3, 2::3] = np.where(c4, F, E)
    return out


def scalex(a, n):
    """Scale2x for 2, Scale3x for 3, Scale2x twice (Scale4x) for 4, else Scale2x then nearest."""
    if n == 1:
        return a
    if n % 2 == 0:
        return scalex(scale2x(a), n // 2)
    if n % 3 == 0:
        return scalex(scale3x(a), n // 3)
    return nearest(a, n)


FILTERS = {"nearest": nearest, "scalex": scalex}


# ---------------------------------------------------------------- quantization

def weighted_dist2(a, b):
    """'Redmean' weighted squared RGB distance, arrays of (..., 3) int."""
    rm = (a[..., 0] + b[..., 0]) / 2.0
    d = a - b
    return (2 + rm / 256) * d[..., 0] ** 2 + 4 * d[..., 1] ** 2 + (2 + (255 - rm) / 256) * d[..., 2] ** 2


BAYER4 = (np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) + 0.5) / 16.0


def quantize_tile(rgb, alpha, cands, colours, key, orig, dither=False):
    """One hi-res tile (S x S) -> indices.
    rgb (S,S,3) int: the upscaler's output; alpha (S,S) bool or None: transparent where
    False (when the upscaler kept an alpha channel); cands: allowed indices; colours:
    the 4 12-bit colours; key: the key colour standing for index 0; orig (S,S): the
    nearest-neighbour upscale of the original indices, which wins ties.
    Returns (indices, squared error per pixel)."""
    refs = []
    for i in cands:
        refs.append(np.array(key if i == 0 else rgb_of(np.int32(colours[i] & 0x0FFF)), dtype=np.float64))
    refs = np.stack(refs)                                        # (K, 3)
    d = np.stack([weighted_dist2(rgb.astype(np.float64), r) for r in refs])   # (K, S, S)
    ci = np.array(cands)
    # ties: prefer the original index (tiny bias)
    for k, i in enumerate(cands):
        d[k] -= np.where(orig == i, 1e-6, 0)
    if dither and len(cands) > 1:
        order = np.argsort(d, axis=0)
        first, second = order[0], order[1]
        d1 = np.take_along_axis(d, first[None], 0)[0]
        d2 = np.take_along_axis(d, second[None], 0)[0]
        # t = how far the pixel is from the nearest towards the second nearest (0-0.5);
        # take the second where t beats the ordered threshold (4x4 Bayer).
        r1, r2 = np.sqrt(np.maximum(d1, 0)), np.sqrt(np.maximum(d2, 0))
        t = r1 / np.maximum(r1 + r2, 1e-9)
        S = rgb.shape[0]
        th = np.tile(BAYER4, (S // 4 + 1, S // 4 + 1))[:S, :S]
        pick = np.where(t > th, second, first)
        idx = ci[pick]
        err = np.take_along_axis(d, pick[None], 0)[0]
    else:
        pick = np.argmin(d, axis=0)
        idx = ci[pick]
        err = np.take_along_axis(d, pick[None], 0)[0]
    if alpha is not None and 0 in cands:
        idx = np.where(alpha, idx, 0)
        err = np.where(alpha, err, 0)
    return idx.astype(np.uint8), err


def unflip(a, hflip, vflip):
    """Art cropped from a picture (as shown) back into the tile's own orientation."""
    if hflip:
        a = a[:, ::-1]
    if vflip:
        a = a[::-1]
    return a


# ---------------------------------------------------------------- pack image files
# cf2-gfx/2 art: indexed images (colour indices 0-3) and RGB detail, as PNG (default) or
# binary netpbm (PGM P5 / PPM P6). The renderer reads both (src/hires/art.h).

def _png_chunk(t, data):
    return struct.pack(">I", len(data)) + t + data + struct.pack(">I", zlib.crc32(t + data) & 0xFFFFFFFF)


def write_index_png(path, a):
    """Indexed art as a 2-bit greyscale PNG (values 0-3 stored as they are; 4 pixels a
    byte). Our own writer: Pillow writes greyscale only at 8 bits."""
    a = np.ascontiguousarray(a, dtype=np.uint8)
    h, w = a.shape
    if a.max(initial=0) > 3:
        raise ValueError("index art holds a value > 3")
    pw = (w + 3) // 4 * 4
    p = np.zeros((h, pw), dtype=np.uint8)
    p[:, :w] = a
    packed = (p[:, 0::4] << 6) | (p[:, 1::4] << 4) | (p[:, 2::4] << 2) | p[:, 3::4]
    raw = np.hstack([np.zeros((h, 1), dtype=np.uint8), packed]).tobytes()   # filter 0 per row
    png = (b"\x89PNG\r\n\x1a\n" + _png_chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 2, 0, 0, 0, 0)) +
           _png_chunk(b"IDAT", zlib.compress(raw, 9)) + _png_chunk(b"IEND", b""))
    Path(path).write_bytes(png)


def write_rgb_png(path, a):
    Image.fromarray(np.ascontiguousarray(a, dtype=np.uint8), "RGB").save(path, compress_level=9)


def write_pgm(path, a):
    a = np.ascontiguousarray(a, dtype=np.uint8)
    Path(path).write_bytes(b"P5\n%d %d\n3\n" % (a.shape[1], a.shape[0]) + a.tobytes())


def write_ppm(path, a):
    a = np.ascontiguousarray(a, dtype=np.uint8)
    Path(path).write_bytes(b"P6\n%d %d\n255\n" % (a.shape[1], a.shape[0]) + a.tobytes())


def read_netpbm(path):
    data = Path(path).read_bytes()
    toks, pos = [], 0
    pat = re.compile(rb"\s*(#[^\n]*\n\s*)*(\S+)")
    while len(toks) < 4:
        m = pat.match(data, pos)
        if not m:
            raise ValueError("bad header")
        toks.append(m.group(2))
        pos = m.end()
    magic, w, h, mx = toks[0], int(toks[1]), int(toks[2]), int(toks[3])
    pos += 1
    ch = {b"P5": 1, b"P6": 3}.get(magic)
    if ch is None or mx > 255:
        raise ValueError("not a binary 8-bit PGM/PPM (%r, maxval %d)" % (magic, mx))
    px = np.frombuffer(data, dtype=np.uint8, count=w * h * ch, offset=pos)
    return magic.decode(), w, h, mx, px.reshape(h, w, ch) if ch == 3 else px.reshape(h, w)


def read_image(path):
    """(kind, w, h, maxval, pixels): kind 'P5'/'P6' for netpbm, 'grey'/'rgb' for PNG (the
    stored grey values, unscaled, as the renderer reads them; palette PNGs refused)."""
    path = Path(path)
    with open(path, "rb") as f:
        head = f.read(26)
    if not head.startswith(b"\x89PNG\r\n\x1a\n"):
        return read_netpbm(path)
    depth, ctype = head[24], head[25]
    if ctype == 3:
        raise ValueError("palette PNG (indexed art must be greyscale, detail RGB)")
    im = Image.open(path)
    if ctype in (0, 4):
        a = np.asarray(im.convert("L") if im.mode not in ("L", "I", "I;16") else im)
        if a.dtype != np.uint8:
            a = (a >> 8).astype(np.uint8)
        if depth < 8:
            a = (a // (255 // ((1 << depth) - 1))).astype(np.uint8)   # Pillow scales low depths
        return "grey", a.shape[1], a.shape[0], 255, a
    a = np.asarray(im.convert("RGB"))
    return "rgb", a.shape[1], a.shape[0], 255, a
