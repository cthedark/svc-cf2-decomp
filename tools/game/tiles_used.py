#!/usr/bin/env python3
"""Which tiles a screen uses: the union of the tile numbers the two scroll-plane
maps and the shown sprites reference, over memory dumps of CPU 0x4000-0xBFFF
(`cf2-gfx-shot --dump-at F,...` writes them as d_FRAME.bin).

  tools/game/tiles_used.py DIR LO-HI [LO-HI ...]     # union per frame range
  tools/game/tiles_used.py DIR LO-HI --tiles A-B      # per frame, only tiles A-B (hex)

Used to find tiles a screen leaves free before readable code draws into more of
them (docs/notes-game.md, 2026-11-22 wave 6, cards worker)."""
import glob
import os
import sys


def used(d):
    m = lambda a: d[a - 0x4000]
    s = set()
    for base in (0x9000, 0x9800):  # scroll planes 1 and 2: 32 x 32 u16 entries, tile = bits 0-8
        for i in range(1024):
            s.add((m(base + 2 * i) | (m(base + 2 * i + 1) << 8)) & 0x1FF)
    for i in range(64):  # sprites: tile low byte, attributes (bit 0 = tile bit 8, bits 3-4 = priority)
        a = 0x8800 + 4 * i
        if m(a + 1) & 0x18:
            s.add(m(a) | ((m(a + 1) & 1) << 8))
    return s


def ranges(s):
    out = []
    for t in sorted(s):
        if out and t == out[-1][1] + 1:
            out[-1][1] = t
        else:
            out.append([t, t])
    return ' '.join(f'{a:03X}-{b:03X}' if a != b else f'{a:03X}' for a, b in out)


def main():
    args = sys.argv[1:]
    only = None
    if '--tiles' in args:
        i = args.index('--tiles')
        a, b = (int(x, 16) for x in args[i + 1].split('-'))
        only = set(range(a, b + 1))
        del args[i:i + 2]
    d = args[0]
    files = sorted(glob.glob(os.path.join(d, 'd_*.bin')))
    for span in args[1:]:
        lo, hi = (int(x) for x in span.split('-'))
        u, n = set(), 0
        for f in files:
            fr = int(os.path.basename(f)[2:-4])
            if lo <= fr <= hi:
                s = used(open(f, 'rb').read())
                n += 1
                if only is not None:
                    print(fr, ranges(s & only))
                u |= s
        if only is None:
            print(f'frames {lo}-{hi} ({n} dumps): {ranges(u)}')
            print(f'  free: {ranges(set(range(512)) - u)}')


if __name__ == '__main__':
    main()
