#!/usr/bin/env python3
"""Turns a .steps file (relative timing) into an ngpc-run input script.

usage: mkscript.py IN.steps OUT.txt

Steps, one per line ('#' starts a comment):
  wait N                      nothing pressed for N frames
  tap BUTTONS [N] [xR] [gG]   press BUTTONS for N frames (default 4), release for G
                              frames (default 26); repeat R times (default 1)
  hold BUTTONS N              press BUTTONS for N frames, then release
  cut N                       drop every press from frame N on; continue from N
  include FILE                the steps of another .steps file (path relative to this one)
  mark NAME                   writes "# NAME: frame F" into the output
  repeat N ... end            the steps in between, N times (blocks may nest; marks
                              inside get ".k" appended)
BUTTONS uses the input-script names joined with '+' (A, B, O, up, down, left, right).
The output is the plain "FRAME BUTTONS" format that both ngpc-run --input and the
hooked Mednafen oracle (work/oracle/run_cvs.sh) read.
"""
import os
import sys


def expand(path, depth=0):
    """Lines of a .steps file with 'include OTHER.steps' replaced (path relative to the file)."""
    if depth > 8:
        raise SystemExit("include nesting too deep")
    base = os.path.dirname(path)
    with open(path) as fh:
        for raw in fh:
            words = raw.split("#", 1)[0].split()
            if words and words[0] == "include":
                yield from expand(os.path.join(base, words[1]), depth + 1)
            else:
                yield raw


def unroll(lines):
    """Expands 'repeat N' ... 'end' blocks."""
    lines = list(lines)
    out = []
    i = 0
    while i < len(lines):
        words = lines[i].split("#", 1)[0].split()
        if words and words[0] == "repeat":
            depth, j = 1, i + 1
            while j < len(lines):
                w = lines[j].split("#", 1)[0].split()
                if w and w[0] == "repeat":
                    depth += 1
                elif w and w[0] == "end":
                    depth -= 1
                    if depth == 0:
                        break
                j += 1
            if j >= len(lines):
                raise SystemExit("repeat without end")
            body = unroll(lines[i + 1:j])
            for k in range(int(words[1])):
                for b in body:
                    w = b.split("#", 1)[0].split()
                    out.append(f"mark {' '.join(w[1:])}.{k + 1}\n" if w and w[0] == "mark" else b)
            i = j + 1
        elif words and words[0] == "end":
            raise SystemExit("end without repeat")
        else:
            out.append(lines[i])
            i += 1
    return out


def build(lines):
    lines = unroll(lines)
    out = ["0 -"]
    marks = []
    f = 0
    for raw in lines:
        line = raw.split("#", 1)[0].split()
        if not line:
            continue
        op, args = line[0], line[1:]
        if op == "wait":
            f += int(args[0])
        elif op == "tap":
            btn = args[0]
            n, r, g = 4, 1, 26
            for a in args[1:]:
                if a.startswith("x"):
                    r = int(a[1:])
                elif a.startswith("g"):
                    g = int(a[1:])
                else:
                    n = int(a)
            for _ in range(r):
                out.append(f"{f} {btn}")
                f += n
                out.append(f"{f} -")
                f += g
        elif op == "hold":
            out.append(f"{f} {args[0]}")
            f += int(args[1])
            out.append(f"{f} -")
        elif op == "cut":
            # drop every press from frame N on and continue from N with nothing held
            n = int(args[0])
            kept = []
            for e in out:
                if e.startswith("#") or int(e.split()[0]) < n:
                    kept.append(e)
            out = kept + [f"{n} -"]
            marks = [(m, fr) for m, fr in marks if fr < n]
            f = n
        elif op == "mark":
            out.append(f"# {' '.join(args)}: frame {f}")
            marks.append((" ".join(args), f))
        else:
            raise SystemExit(f"unknown step: {raw.strip()}")
    out.append(f"# end: frame {f}")
    return out, f, marks


if __name__ == "__main__":
    src, dst = sys.argv[1], sys.argv[2]
    body, end, marks = build(expand(src))
    with open(dst, "w") as fh:
        fh.write(f"# Generated from {src.split('/')[-1]} by mkscript.py; edit the .steps file.\n")
        fh.write("\n".join(body) + "\n")
    print(f"{dst}: {end} frames")
    for name, fr in marks:
        print(f"  {fr:6d} {name}")
