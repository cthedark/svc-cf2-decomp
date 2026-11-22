#!/usr/bin/env python3
"""Compare ngpc-run --coverage output with the static function list.

usage: coverage_diff.py COV [COV ...] [--functions config/functions.txt]
                        [--bodies BODIES] [--instr INSTR_INDEX]
                        [--write-runtime config/runtime_functions.txt]
                        [--unreached PATH] [--outside PATH]

COV files are unioned. BODIES (optional) lists Ghidra function bodies as
"entry start end_inclusive name" lines (work/cov/ghidra/DumpBodies.java); without
it a function is taken to cover [entry, next function entry). INSTR_INDEX
(optional, work/ghidra/out/instr_index.txt) is Ghidra's "addr len mnemonic" list
and is used to find executed instructions Ghidra never decoded.

Reports, for cartridge ROM code (0x200000-0x3FFFFF):
  - known functions whose entry ran, and the share of them;
  - executed instruction bytes against Ghidra's decoded instruction bytes;
  - executed instructions outside every known function body;
  - executed instruction starts Ghidra did not decode;
  - call / interrupt-handler targets that are not function entries: the
    runtime-only functions.
"""
import argparse
import bisect
import sys
from collections import defaultdict

ROM_LO, ROM_HI = 0x200000, 0x400000


def read_cov(paths):
    insns = {}    # addr -> (len, owner)
    targets = {}  # addr -> [kinds set, first_frame, count, from, file]
    for p in paths:
        for line in open(p):
            if not line or line[0] == "#":
                continue
            f = line.split()
            if f[0] == "I":
                a = int(f[1], 16)
                if a not in insns:
                    insns[a] = (int(f[2]), int(f[3], 16))
            elif f[0] == "T":
                a = int(f[1], 16)
                t = targets.get(a)
                if t is None:
                    targets[a] = [set(f[2]), int(f[3]), int(f[4]), int(f[5], 16), p]
                else:
                    t[0] |= set(f[2])
                    t[2] += int(f[4])
    return insns, targets


def read_functions(path):
    fns = {}
    for line in open(path):
        if line.startswith("#") or not line.strip():
            continue
        a, size, name = line.split()[:3]
        fns[int(a, 16)] = (int(size), name)
    return fns


def read_bodies(path, fns):
    ranges = []  # (start, end_exclusive, entry)
    if path:
        for line in open(path):
            e, s, t = (int(x, 16) for x in line.split()[:3])
            ranges.append((s, t + 1, e))
    else:
        entries = sorted(fns)
        for i, e in enumerate(entries):
            nxt = entries[i + 1] if i + 1 < len(entries) else e + fns[e][0]
            ranges.append((e, nxt, e))
    ranges.sort()
    return ranges


class Bodies:
    def __init__(self, ranges):
        self.r = ranges
        self.starts = [x[0] for x in ranges]

    def owner(self, a):
        i = bisect.bisect_right(self.starts, a) - 1
        # ranges of different functions can overlap (shared tails); scan back a little
        best = None
        for j in range(i, max(-1, i - 8), -1):
            s, t, e = self.r[j]
            if s <= a < t:
                best = e
                break
        return best


def read_instr(path):
    starts = {}
    if path:
        for line in open(path):
            f = line.split()
            starts[int(f[0], 16)] = int(f[1])
    return starts


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cov", nargs="+")
    ap.add_argument("--functions", default="config/functions.txt")
    ap.add_argument("--bodies")
    ap.add_argument("--instr")
    ap.add_argument("--write-runtime")
    ap.add_argument("--unreached")
    ap.add_argument("--outside")
    ap.add_argument("--keep", help="an existing runtime list whose entries are kept when these runs miss them")
    ap.add_argument("--per-script", action="store_true", help="also print the known functions each COV file reaches")
    a = ap.parse_args()

    insns, targets = read_cov(a.cov)
    fns = read_functions(a.functions)
    bodies = Bodies(read_bodies(a.bodies, fns))
    instr = read_instr(a.instr)

    rom = {k: v for k, v in insns.items() if ROM_LO <= k < ROM_HI}
    ram = {k: v for k, v in insns.items() if 0x4000 <= k < 0xC000}
    rom_bytes = sum(v[0] for v in rom.values())
    print(f"executed instruction starts: {len(rom)} in cartridge ROM ({rom_bytes} bytes), {len(ram)} in RAM "
          f"({', '.join(f'{x:04X}' for x in sorted({v[1] for v in ram.values()}))} as owners)")

    rom_fns = {e: v for e, v in fns.items() if ROM_LO <= e < ROM_HI}
    reached = {e for e in rom_fns if e in insns}
    print(f"known ROM functions reached: {len(reached)} of {len(rom_fns)} ({100.0 * len(reached) / len(rom_fns):.1f}%)")
    by_kind = defaultdict(lambda: [0, 0])
    for e, (_, name) in rom_fns.items():
        k = name.split("_")[0]
        by_kind[k][1] += 1
        if e in reached:
            by_kind[k][0] += 1
    print("  by name prefix: " + ", ".join(f"{k} {r}/{n}" for k, (r, n) in sorted(by_kind.items())))
    if a.per_script:
        per = {p: {e for e in rom_fns if e in read_cov([p])[0]} for p in a.cov}
        for p in a.cov:
            others = set().union(*(per[q] for q in a.cov if q != p))
            print(f"  {p.split('/')[-1]}: {len(per[p])} ({100.0 * len(per[p]) / len(rom_fns):.1f}%), "
                  f"{len(per[p] - others)} reached by no other script")
    if instr:
        ghidra_bytes = sum(n for s, n in instr.items() if ROM_LO <= s < ROM_HI)
        hit = sum(rom[s][0] for s in rom if s in instr)
        print(f"Ghidra-decoded ROM instruction bytes executed: {hit} of {ghidra_bytes} ({100.0 * hit / ghidra_bytes:.1f}%)")
        undecoded = sorted(s for s in rom if s not in instr)
        print(f"executed ROM instruction starts Ghidra did not decode: {len(undecoded)}")
        for s in undecoded[:20]:
            print(f"  {s:06X}")
    else:
        undecoded = []

    outside = sorted(s for s in rom if bodies.owner(s) is None)
    groups = []
    for s in outside:
        if groups and s <= groups[-1][1] + 8:
            groups[-1][1] = s + rom[s][0] - 1
            groups[-1][2] += 1
        else:
            groups.append([s, s + rom[s][0] - 1, 1])
    print(f"executed ROM instructions outside every known function body: {len(outside)} in {len(groups)} runs")
    for g in groups[:40]:
        print(f"  {g[0]:06X}-{g[1]:06X} ({g[2]} instructions, run-time owner {rom[g[0]][1]:06X})")
    if a.outside:
        with open(a.outside, "w") as fh:
            for g in groups:
                fh.write(f"{g[0]:06X} {g[1]:06X} {g[2]} {rom[g[0]][1]:06X}\n")

    # Runtime-only functions: call and interrupt-handler targets that are not
    # function entries. (Jump targets outside every body are in the runs above.)
    new = []
    for t, (kinds, ff, cnt, frm, src) in sorted(targets.items()):
        if t in fns or not (kinds & {"c", "C", "v"}):
            continue
        owner = bodies.owner(t) if ROM_LO <= t < ROM_HI else None
        if t >= 0xFF0000:
            continue
        if ROM_LO <= t < ROM_HI:
            where = "undecoded" if (instr and t not in instr) else (f"inside:{owner:06X}" if owner is not None else "none")
        else:
            where = "ram"
        new.append((t, "".join(sorted(kinds)), where, frm, src.split("/")[-1].rsplit(".", 1)[0], ff))
    print(f"runtime-only targets (not entries in {a.functions}): {len(new)}")
    for t, k, w, frm, src, ff in new[:60]:
        print(f"  {t:06X} {k:4s} {w:16s} from {frm:06X} ({src}, frame {ff})")
    kept = {}
    if a.keep:
        # entries an earlier run found: still facts about the ROM even when these
        # runs (other timing, other cards dealt) did not reach them
        seen = {t for t, *_ in new}
        for line in open(a.keep):
            if line.startswith("#") or not line.strip():
                continue
            t = int(line.split()[0], 16)
            if t not in seen and t not in fns:
                kept[t] = line if line.endswith("\n") else line + "\n"
        print(f"kept from {a.keep}: {len(kept)} entries these runs did not reach")
    if a.write_runtime:
        lines = {t: f"{t:06x} {k} {w} {frm:06x} {src}\n" for t, k, w, frm, src, ff in new}
        lines.update(kept)
        with open(a.write_runtime, "w") as fh:
            fh.write("# Code entry points observed at run time that are not function entries in\n"
                     "# config/functions.txt (Ghidra). Facts about the ROM, no ROM bytes.\n"
                     "# Generated by tools/coverage_diff.py from ngpc-run --coverage runs of tests/inputs/*.\n"
                     "# Columns: cpu_addr kinds where from first_script\n"
                     "#   kinds: c call, C computed call, v interrupt handler, j jump, J computed jump\n"
                     "#   where: inside:<entry> = inside that Ghidra function's body (a mid-function entry),\n"
                     "#          none = outside every function body, undecoded = Ghidra decoded no\n"
                     "#          instruction starting here, ram = code in RAM\n"
                     "#   from: pc of the first instruction seen transferring there\n")
            if kept:
                fh.write(f"# {len(kept)} entries kept from an earlier list (--keep): not reached by these runs.\n")
            for t in sorted(lines):
                fh.write(lines[t])
    if a.unreached:
        with open(a.unreached, "w") as fh:
            for e in sorted(set(rom_fns) - reached):
                fh.write(f"{e:06x} {rom_fns[e][0]} {rom_fns[e][1]}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
