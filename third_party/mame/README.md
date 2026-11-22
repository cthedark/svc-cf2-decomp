# MAME-derived files (BSD-3-Clause)

Source: https://github.com/mamedev/mame, commit `6f9a2f023e1a951ba34f289d6a4d214a9578676b`
(November 2026). License: `third_party/mame/LICENSE`. Every file keeps its original
`license:BSD-3-Clause` / `copyright-holders:` header, plus a note on what changed.

| Our file | Upstream file | Changes |
|---|---|---|
| `src/cpu/tlcs900/900tbl.hxx` | `src/devices/cpu/tlcs900/900tbl.hxx` | none (header note only) |
| `src/cpu/tlcs900/900htbl.hxx` | `src/devices/cpu/tlcs900/900htbl.hxx` | opcode 0x1F -> `op_HLE` |
| `src/cpu/tlcs900/tlcs900.h`, `tlcs900.cpp` | same names | MAME device plumbing removed; `run()`, bus virtuals, register accessors, HLE hook, trace hook added; static recompiler (2026-11-21): `tlcs900_access<N>` friend declarations (also in `tlcs900h_device`), `run_hook`/`run_hook_ctx` checked at the top of `run()`, explicit instantiations of the ALU/shift/carry-flag helper templates; `#include <iterator>` added for libstdc++ (dasm900.cpp likewise gets `<algorithm>`) |
| `src/cpu/tlcs900/tmp95c061.h`, `tmp95c061.cpp` | same names | address map as a switch, std::function hooks, serial reduced to registers, timer/DMA requests set `m_check_irqs`; static recompiler (2026-11-21): `tlcs900_access<N>` friend declaration, `recomp_quiet()`; timing (2026-11-21): T01MOD (0x24) and T23MOD (0x28) read back what was written (`t01mod_r`/`t23mod_r`; MAME maps them write-only), and the states of a micro-DMA transfer also clock the prescaler and the A/D (`tlcs900_check_hdma`; MAME added them after the timers had run). The `.cpp` is generated in full by `tools/vendor/adapt_tmp95c061.py` from the upstream file (`--check` confirms the tree matches); the `.h` is edited by hand |
| `src/cpu/tlcs900/dasm900.h`, `dasm900.cpp` | same names | include lines only |
| `src/ngpc/t6w28.h`, `t6w28.cpp` | `src/devices/sound/t6w28.{h,cpp}` | stream/device plumbing replaced (built by `tools/vendor/adapt_t6w28.py`) |

`src/cpu/tlcs900/mame_compat.h` and `dasm_compat.h` are our own (MIT). They supply the
MAME type names the files above expect.
