#!/usr/bin/env python3
"""Cross-check Ghidra's TLCS-900/H decoding against ngdis (jounikor/ngdis).

Runs one ngdis linear sweep over the code area and compares it with
work/ghidra/out/instr_index.txt (written by NgpcExport.java). At every address where
both decoders start an instruction, it compares the instruction length and the mnemonic
(after mapping known spelling differences). ngdis sweeps linearly, so it loses sync inside
data and the comparison only counts addresses where both agree an instruction starts.

Usage: crosscheck_ngdis.py [--ngd PATH] [--start 200000] [--end 270000]
Writes work/ghidra/out/crosscheck_ngdis.txt (mismatches with instruction text; git-ignored)
and prints counts.
"""
import argparse
import re
import subprocess
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ROM = ROOT / "rom" / "SNK vs. Capcom - Card Fighters 2 - Expand Edition (Japan).ngc"

# ngdis spelling -> Ghidra module spelling
ALIAS = {
    "di": "ei",          # ngdis prints `ei 7` as DI
    "ldl": "ld",
    "ldw": "ld",
    "ldb": "ld",
    "jrl": "jrl",
    "calr": "calr",
    "ldiw": "ldiw",
}
# ngdis lines: "AAAAAAAA: <hex bytes, 18-column field>MNEMONIC operands". The mnemonic
# starts at column 28 (hex-looking mnemonics such as ADD rule out a regex split).
LINE = re.compile(r"^([0-9A-F]{8}): ")


def ngdis_sweep(ngd: str, start: int, end: int) -> dict:
    out = subprocess.run([ngd, "-S", f"{start:x}", "-E", f"{end:x}", str(ROM)],
                         capture_output=True, text=True, check=True).stdout
    rows = []
    for line in out.splitlines():
        m = LINE.match(line)
        if m and len(line) > 28:
            rows.append((int(m.group(1), 16), line[28:].split()[0].lower()))
    # ngdis does not always print every byte of an instruction (e.g. `C7 35` for the
    # 3-byte C7 35 A8), so the length is the distance to the next instruction.
    res = {}
    for (addr, mn), (nxt, _) in zip(rows, rows[1:]):
        res[addr] = (nxt - addr, mn)
    return res


def norm(m: str) -> str:
    m = m.lower()
    m = ALIAS.get(m, m)
    return m


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--ngd", default=str(ROOT / "work/thirdparty/ngdis/ngd"))
    ap.add_argument("--start", default="200000")
    ap.add_argument("--end", default="270000")
    a = ap.parse_args()
    start, end = int(a.start, 16), int(a.end, 16)

    gh = {}
    for line in (ROOT / "work/ghidra/out/instr_index.txt").read_text().splitlines():
        ad, ln, mn = line.split()
        ad = int(ad, 16)
        if start <= ad < end:
            gh[ad] = (int(ln), mn)
    ng = ngdis_sweep(a.ngd, start, end)

    both = sorted(set(gh) & set(ng))
    len_bad, mn_bad = [], Counter()
    mn_examples = {}
    for ad in both:
        gl, gm = gh[ad]
        nl, nm = ng[ad]
        if gl != nl:
            len_bad.append((ad, gl, gm, nl, nm))
        elif norm(nm) != norm(gm):
            key = (norm(gm), norm(nm))
            mn_bad[key] += 1
            mn_examples.setdefault(key, ad)

    rep = ROOT / "work/ghidra/out/crosscheck_ngdis.txt"
    with rep.open("w") as f:
        f.write(f"ghidra instructions in range: {len(gh)}\n")
        f.write(f"compared (both start an instruction): {len(both)}\n")
        f.write(f"length mismatches: {len(len_bad)}\n")
        for ad, gl, gm, nl, nm in len_bad[:300]:
            f.write(f"  {ad:06x} ghidra {gl} {gm} | ngdis {nl} {nm}\n")
        f.write(f"mnemonic mismatches (same length): {sum(mn_bad.values())}\n")
        for (gm, nm), n in mn_bad.most_common():
            f.write(f"  {n:6d} ghidra {gm} / ngdis {nm}  e.g. {mn_examples[(gm, nm)]:06x}\n")
    print(f"ghidra instructions {len(gh)}, compared {len(both)}, length mismatches {len(len_bad)}, "
          f"mnemonic mismatches {sum(mn_bad.values())} -> {rep}")


if __name__ == "__main__":
    main()
