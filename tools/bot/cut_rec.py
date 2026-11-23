#!/usr/bin/env python3
"""Cuts an ngpc-run --record script at a frame and writes it with header notes.

  tools/bot/cut_rec.py IN.txt END_FRAME OUT.txt [--save work/bot/X.sav] [--note "line"]...

Keeps every pad change before END_FRAME, releases the pad at END_FRAME and ends the script
there ("# end: frame END_FRAME"). --save adds the "# save: PATH" line that
tools/l10n/probe_all.sh and tools/game/run_cov.sh read (the run starts from a copy of that
save instead of a fresh cart). Each --note becomes a "# " header line.
"""
import argparse


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("inp")
    ap.add_argument("end", type=int)
    ap.add_argument("out")
    ap.add_argument("--save")
    ap.add_argument("--note", action="append", default=[])
    a = ap.parse_args()
    lines = []
    last = "-"
    for ln in open(a.inp):
        if ln.startswith("#") or not ln.strip():
            continue
        fr, pad = ln.split(None, 1)
        if int(fr) >= a.end:
            break
        lines.append(f"{int(fr)} {pad.strip()}")
        last = pad.strip()
    if last != "-":
        lines.append(f"{a.end} -")
    with open(a.out, "w") as f:
        for n in a.note:
            f.write(f"# {n}\n")
        if a.save:
            f.write(f"# save: {a.save}\n")
        for ln in lines:
            f.write(ln + "\n")
        f.write(f"# end: frame {a.end}\n")


if __name__ == "__main__":
    main()
