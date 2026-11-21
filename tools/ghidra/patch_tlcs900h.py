#!/usr/bin/env python3
"""Local fixes to the ghidra-tlcs900h processor module (nevesnunes/ghidra-tlcs900h @ 4679796).

Patch 1, "always" branches. Upstream decodes `jr T,x`, `jrl T,x`, `jp T,(reg)`,
`call T,(reg)` and `ret T` with the generic `cc` constructors, whose p-code is
`if (cc) goto ...` with cc = 1. Ghidra's flow analysis still types them CONDITIONAL_*, so it
disassembles the bytes after every unconditional `jr`/`jp` as code. `jr T` (opcode 0x68) is
the plain short jump, so this hits nearly every function. The patch inserts, before each
generic constructor, a copy constrained to cc == T with no condition in its body. SLEIGH
prefers the more specific pattern. The display drops the "T," as MAME's disassembler does.

Patch 2, LDX length. Upstream decodes `ldx (n),#` (opcode 0xF7) as 3 bytes. The real
encoding is 6 bytes, F7 xx n xx # xx: MAME's tlcs900 core (op_LDX in 900tbl.hxx) reads five
operand bytes and uses the 2nd and 4th, and ngdis prints the same 6-byte form.

Usage: patch_tlcs900h.py <module data/languages dir>
Idempotent: each patch has a marker and is skipped if the marker is already present.
"""
import re
import sys
from pathlib import Path

MARK_T = "# cvs-cf2-decomp: cc=T specialisation"
MARK_LDX = "# cvs-cf2-decomp: 6-byte ldx"
HEAD = re.compile(r"^:(jp|jr|jrl|call|ret)\s+(w_cc|cc)\b")
LDX_OLD = ":ldx (addr8),imm8 is op_00_07=0xf7 ; addr8 ; imm8 { addr8 = imm8; }\n"
LDX_NEW = (MARK_LDX + "\n"
           # padding bytes use distinct unconstrained fields: SLEIGH refuses a field twice
           ":ldx (addr8),imm8 is op_00_07=0xf7 ; op_04_07 ; addr8 ; simm8 ; imm8 ; flags_00_03"
           " { addr8 = imm8; }\n")


def specialise(block: str) -> str:
    display, rest = block.split(" is ", 1)
    display = re.sub(r"\b(w_cc|cc)\s*,\s*", "", display)
    display = re.sub(r"\s+\b(w_cc|cc)\b\s*$", "", display)
    rest = rest.replace("cc & flags_00_03", "flags_00_03=0x8")
    rest = rest.replace("w_cc & w_flags_08_11", "w_flags_08_11=0x8")
    rest = re.sub(r"[ \t]*if \(!(w_cc|cc)\) goto (<done>|inst_next);[ \t]*\n?", "", rest)
    rest = re.sub(r"if \((w_cc|cc)\) goto ", "goto ", rest)
    rest = re.sub(r"\n<done>\n", "\n", rest)
    return display + " is " + rest


def patch_always(text: str) -> tuple[str, int]:
    if MARK_T in text:
        return text, 0
    lines = text.splitlines(keepends=True)
    out, i, n = [], 0, 0
    while i < len(lines):
        line = lines[i]
        if HEAD.match(line):
            j = i
            block = line
            if line.count("{") > line.count("}"):
                while not lines[j].startswith("}"):
                    j += 1
                    block += lines[j]
            spec = MARK_T + "\n" + specialise(block)
            out.append(spec if spec.endswith("\n") else spec + "\n")
            out.extend(lines[i:j + 1])
            i = j + 1
            n += 1
            continue
        out.append(line)
        i += 1
    return "".join(out), n


def patch_ldx(text: str) -> tuple[str, int]:
    if MARK_LDX in text or LDX_OLD not in text:
        return text, 0
    return text.replace(LDX_OLD, LDX_NEW), 1


def main() -> None:
    d = Path(sys.argv[1])
    for name in ("tlcs900h.sinc", "dst_mem.sinc"):
        p = d / name
        text, n_t = patch_always(p.read_text())
        text, n_l = patch_ldx(text)
        p.write_text(text)
        print(f"{name}: {n_t} cc=T constructors added, {n_l} ldx constructor replaced")


if __name__ == "__main__":
    main()
