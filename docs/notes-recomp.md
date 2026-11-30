# Static recompiler notes (Phase 4, first stage)

A dated evidence log for `src/recomp/` (the `cf2-recomp` tool), `src/recomp_rt/` (its
runtime), `src/apps/cf2/` and `src/apps/cf2-verify/`. Each claim gives the method and a
confidence: **confirmed** (checked by running it), **likely** (follows from reading the
code, not separately tested), **guess** (chosen, not checked). Corrections go below the
original entry; nothing is deleted.

Design reference: GLITCHKISS/Sonic-Pocket `docs/recomp-plan.md` (read for the approach
only; that repository has no license and none of its code was used).

## 2026-11-21

### Build

```
cmake -S . -B work/build-recomp -DCMAKE_PREFIX_PATH=/opt/homebrew \
      -DCF2_ROM="rom/<your rom>.ngc" [-DCF2_EXTRA_FUNCTIONS=work/recomp/extra_functions.txt] [-DCF2_READABLE=ON]
cmake --build work/build-recomp -j12
./work/build-recomp/cf2-verify --rom "rom/<your rom>.ngc" --frames 1500 --input work/input/press_a.txt
./work/build-recomp/cf2 --rom "rom/<your rom>.ngc"            # window; --interpreter for the interpreter
```

- Without `CF2_ROM` only `cf2-recomp` and the runtime libraries are built; all existing
  targets and `ctest` are unchanged (confirmed: fresh `work/build-recomp-norom`, 4/4 tests pass).
- With `CF2_ROM`, `cf2-recomp` runs at build time and writes `<build>/generated/`
  (`cf2_gen.h`, `cf2_gen_00..47.cpp`, `cf2_gen_table.cpp`, `cf2_gen_summary.txt`). Nothing
  is written into the source tree. Files are rewritten only when their content changes.
- Inputs: `config/functions.txt` (`--functions`, routine entries); `config/runtime_functions.txt`
  when it exists at configure time and any `CF2_EXTRA_FUNCTIONS` files (`--entries`, see
  below). Re-run CMake after `runtime_functions.txt` first appears.
- Options: `CF2_GEN_UNITS` (48), `CF2_GEN_OPT` (`-O1`), `CF2_READABLE` (OFF).
- The top-level `CMakeLists.txt` only gained `include(src/recomp/recomp.cmake)`.

### Design

**Decoding from the interpreter's own tables.** `cf2-recomp` links the CPU library and
creates a sandbox `tmp95c061_device` whose bus reads the ROM image. For each instruction
it reads the primary table entry (`*m_mnemonic`), and for the 15 prefix handlers
(`op_80` ... `op_F0`, `oC8`, `oD8`, `op_E8`) walks the bytes exactly as those functions
read them, recording what they compute at run time (the effective address, register
pre-decrement/post-increment, the cycle-function they add). It then calls the real
`prepare_operands()` on the sandbox twice with different sentinel values in
`m_reg1/m_reg2/m_ea1/m_ea2/m_imm1/m_imm2`: a field that comes out the same in both runs was
set from the instruction bytes; `m_ea1` equal to the `m_ea2` sentinel is the `p_M` copy.
The byte count is the sandbox PC delta. Method: code; confidence: confirmed by the
self-check below.

- `cf2-recomp --self-check` runs every decoded instruction through the real
  `execute_op()` in the sandbox with random registers (3 rounds) and compares the
  opcode, every statically known field, the run-time effective address and (for
  non-control-flow handlers) the end PC with what the generated code would produce.
  Result: 236,517 runs over 79,443 instructions, **0 mismatches**. Confidence: confirmed.
- Against MAME's disassembler (`dasm900`) all lengths agree except 5 `ldx` at
  0x247262-0x24729A: dasm900 reports 1 byte, the interpreter's `op_LDX` reads 5 more
  bytes itself (6 in total). The recompiler follows the interpreter. Confidence: confirmed.
- Handlers never write the operand fields; only the prefix functions and
  `prepare_operands()` do (method: scan of every handler body in `900tbl.hxx` for
  assignments to `m_ea1/m_ea2/m_imm1/m_imm2/m_reg1/m_reg2/m_op`; none). Confidence: confirmed.
- Only these handlers change the PC: `JR/JRL/JPI/JPM/CALLI/CALLM/CALR/DJNZB/DJNZW/RET/
  RETCC/RETD/RETI/SWI/SWI900`, the repeating `LDIR/LDDR/LDIRW/LDDRW/CPIR/CPDR/CPIRW/CPDRW`
  (`PC -= 2`), `LDX` (its own `RDOP()`s), and `op_HLE` (the HLE BIOS). Method: grep of
  `m_pc` and `RDOP` in `900tbl.hxx`. Confidence: confirmed. So after every other handler the
  PC is the end of the instruction.

**One generated instruction** = one interpreter step (`tlcs900_device::run()` loop body):

```
L_200102:  // call 0x20495b
	if (R::begin(c, 0x200102u)) goto unwound;   // m_cycles = 0, interrupt check, insn_pc, trace hook
	c.m_imm1.d = 0x20495Bu;                     // what prepare_operands() set from the bytes
	c.m_op = 0x1D;
	c.m_pc.d = 0x200106u;                       // PC as the handler sees it
	c.op_CALLI();                               // the same handler
	c.m_cycles += 10;                           // the table's cycle count
	R::end(c);                                  // A/D, timers, micro-DMA, budget, yield
	R::call(c, &G::f_20495B, 0x20495Bu);        // C++ call
	if (c.m_pc.d != 0x200106u) goto unwound;    // return-address check
```

Prefix cycle functions are called by name (`c.tlcs900h_device::tlcs900_mem_index_cycles()`),
so they are the same functions; the opcode prefetch queue is not refilled (see below).

**Control flow is decided by the PC the handler leaves.** Generated code continues at a
label only when the PC equals that label's address; otherwise it re-dispatches. Every
instruction start of a routine has a label and a `case` in the routine's entry `switch`,
so any instruction can be entered (mid-routine entry). Branches: `goto` inside the routine,
`[[clang::musttail]]` call of another routine's function at its entry, else re-dispatch.
Calls: a C++ call, then the return-address check. `RET/RETD/RETI`: C++ `return`;
`RET cc`/`CALL cc` are taken when SP changed. Computed jumps/calls (`jp (xix)`, `call (XIZ)`
of the task system) go through the runtime's address -> routine table. The C++ stack is
only a cache of the emulated one: when a callee returns somewhere else (task
continuation, popped return address), the frame re-dispatches locally if the PC is in
its routine, else returns so its caller checks (`unwound`). Calls deeper than
`max_depth` (4096) throw to the trampoline at the bottom of the fiber, which carries on
from the PC. Method: code; confidence: confirmed by lockstep, including with the unwind
forced on every nested call (below).

**Interrupts.** `begin()` runs the interrupt check exactly where the interpreter does.
When `tlcs900_check_irqs()` takes an interrupt (SP or PC changed), the handler's first
instruction belongs to the same step, so the runtime sets `m_step_open` and runs the
handler as a nested call; the next `begin()`/interpreter step then skips its own step
start. When the handler's `RETI` returns, the interrupted instruction starts a new step.
Confidence: confirmed (lockstep with 117,418 interrupts in the deck_save run).

**Machine time slices: a fiber.** The machine still calls `cpu.run(n)` four times per line.
`run()` now returns `run_hook()` when one is installed; the runtime's hook sets
`m_icount` and switches to the recompiled CPU's own stack, and `end()` switches back
when `m_icount <= 0`, exactly where `run()`'s loop would stop. The fiber switch is ~30
lines of assembly for aarch64 and x86-64 (System V), Windows Fibers, or POSIX ucontext.
Confidence: confirmed for aarch64 (macOS) and ucontext (macOS, `-DCF2_FIBER_UCONTEXT`,
2,000 frames lockstep); x86-64 and Windows are written but not run.

**Interpreter fallback.** Anything without generated code runs on the interpreter, one
step at a time with the same step body, until the PC reaches generated code (taken
over as a nested call) or the interpreted frame returns (calls/returns counted by
walking the opcode tables for the handler, `final_handler()`). This covers the HLE BIOS
stubs at 0xFF1000-0xFF17FF, the flash routine the game copies to RAM 0x6E00, and ROM code
in no routine. Before interpreting, the prefetch queue is marked for refill; every way
into the interpreter follows a control transfer that already did that. Confidence: likely
(by reading); lockstep confirms for the paths run.

**Run-time entry points.** `--entries FILE` reads addresses seen at run time (the other
worker's `config/runtime_functions.txt`, and `cf2-verify --write-entries PATH`, which lists
the ROM addresses where the interpreter had to take over). An entry that is already an
instruction of a routine is ignored (it is reachable as a mid-routine entry); the rest
become routines. `work/recomp/extra_functions.txt` (not committed, addresses only) holds 95
such entries from the press_a, story_duel and deck_save runs.

### What falls back to the interpreter, and why

Counts from `cf2-verify` (top fallback PCs and the by-region line). Confidence: confirmed.

| Code | Why | press_a 1,500 frames | story_duel 33,000 frames |
|---|---|---|---|
| HLE BIOS stubs: 0xFF1314 VBlank, 0xFF1320 timer 1, 0xFF1324 timer 2, 0xFF1340 DMA2-end, 0xFF1318 Z80 vector stubs, 0xFF1200 SWI 1, 0xFF10xx call stubs | not cartridge code; opcode 0x1F hands off to C++ | 18,943 | 109,987 |
| RAM 0x6E00-0x6E61 flash erase routine (copied from ROM 0x256804) | code in RAM, can change | 34 | 34 |
| cartridge ROM in no routine | not in any function list yet | 0 | 822 |

### Lockstep results

`cf2-verify` runs two machines from the same reset (one interpreter, one recompiled) and
after every frame compares: all CPU registers of all banks, SR/F', the DMA registers,
INTNEST, prescaler/timer counters, interrupt lines and state (`check_irqs`,
`irq_inhibit`, halted), `m_icount` (the cycle budget) and `m_cycles`, `insn_pc`, the
last instruction's operand latches, every TMP95C061 register, work RAM 0x4000-0x6FFF, Z80
RAM 0x7000-0x7FFF, custom I/O 0x80-0xBF, K2GE 0x8000-0xBFFF, the finished frame's
pixels, the Z80 PC and run state, both flash chips (data, state, erase/program counts) and
the shutdown flag. It stops at the first difference with the frame, both PCs and the
differing fields/bytes. Not compared: the opcode prefetch queue (recompiled code does not
refill it; it only matters to the interpreter and is refilled on every entry), audio
samples (made from the same PSG/DAC state, which is compared through I/O and RAM).

All runs on an Apple M3 Pro, `-O1` generated code, routine set from functions.txt +
runtime_functions.txt + extra_functions.txt. Confidence: confirmed.

| Input | Frames | Result | Native | Fallback | Interpreter time | Recompiled time |
|---|---|---|---|---|---|---|
| work/input/press_a.txt (title -> new game -> story intro) | 1,500 | lockstep | 25,781,316 (99.926%) | 18,977 (0.074%) | 1.30 s | 0.63 s |
| work/input/press_a.txt | 6,000 | lockstep | 102,555,810 (99.955%) | 45,977 (0.045%) | 5.08 s | 2.39 s |
| no input (attract) | 3,000 | lockstep | 52,400,417 (99.966%) | 17,633 (0.034%) | 2.68 s | 1.30 s |
| tests/inputs/story_duel.txt (story, a duel) | 33,000 | lockstep | 575,777,568 (99.981%) | 110,843 (0.019%) | 29.5 s | 14.5 s |
| tests/inputs/deck_save.txt (deck edit, save to flash) | 36,500 | lockstep | 636,004,564 (99.981%) | 118,318 (0.019%) | 32.6 s | 16.0 s |
| story_duel, `--max-depth 1` (C++ stack unwound on every nested call: 27,060 unwinds) | 3,000 | lockstep | 99.944% | 0.056% | 2.59 s | 1.35 s |
| story_duel, ucontext fiber build (without extra_functions.txt) | 2,000 | lockstep | 99.717% | 0.283% | 1.77 s | 2.14 s |

- First run, before any run-time entries were added: 1,500 frames of press_a in lockstep
  at 99.123% native; the misses were 0x256CCC-0x256E33, 0x2072DB-0x20734A (interrupt and
  DMA-chain code installed at run time) and others not in functions.txt. Adding the
  entry points `--write-entries` found brought it to 99.936% at 2,000 frames.
- The recompiled machine is about 2x the interpreter; both run far faster than real time
  (33,000 frames is 550 s of play). Per-instruction bookkeeping (three out-of-line calls in
  `end()`) dominates; this stage did not optimise.

### Generated code

| | Default | `CF2_READABLE=ON` |
|---|---|---|
| Routines | 3,821 (3,595 seeds, 24 static call targets, 208 run-time entries) | same |
| Instructions emitted / distinct starts | 88,711 / 79,443 | same |
| Generated C++ | 28.0 MB, 1.12 M lines, 48 units | 23.5 MB |
| `cf2-recomp` run | 0.2 s | 0.2 s |
| Compile of generated code (-O1, 12 jobs) | 21 s wall, 125 s CPU | 25 s wall, 137 s CPU |
| `libcf2_gen.a` / `cf2-verify` | 29.2 MB / 24.4 MB (23.4 MB text) | 30.5 MB / - |

### Readable output (`CF2_READABLE=ON`, stretch)

- Handler bodies are read from `src/cpu/tlcs900/900tbl.hxx` at build time and inlined when
  every operand they use is known (registers by selector, immediates, constant addresses)
  or is the prefix's effective address, and they touch no PC, cycle, interrupt or
  prefetch state. Registers become names (`XIX`, `WA`, `A`, ... from
  `src/recomp_rt/readable.h`, resolved against the current bank like `get_reg()`); flag
  arithmetic calls the interpreter's own `add<T>`/`sub<T>`/... helpers (now explicitly
  instantiated in `tlcs900.cpp`). 63,713 of 88,711 instructions are lifted; the rest keep
  the handler call. Example:

  ```
  L_200110:  // lda XIZ,0x4100
  	if (R::begin(c, 0x200110u)) goto unwound;
  	{ const uint32_t ea_ = 0x4100u; XIZ = ea_; }
  	R::end(c, 6, 0x200114u);
  ```

- Per-block timing: runs of 2-6 lifted register-only instructions (no memory access, no
  IFF/SR-high change, no shift helper, which adds its own cycles) also get a fast path:
  `R::block(c, total)` checks that nothing is pending (`check_irqs`, step open, tracing),
  that the slice will not end, and `tmp95c061_device::recomp_quiet(total)`: no A/D end, no
  micro-DMA transfer pending, and no 8-bit timer can reach its match value within `total`
  states. Then one `tlcs900_handle_timers()` over the sum gives exactly the per-step
  result (the prescaler deltas telescope, also across the 24-bit wrap, since 2^24 is a
  multiple of every tap), and `block_end()` leaves `insn_pc`, `m_cycles`, `m_icount`,
  `irq_inhibit` and the PC as the last step would. Otherwise the per-instruction code
  runs. 7,039 blocks (19,245 instructions); at run time 1-2% of native instructions run in
  fast blocks (most executed instructions are the main loop's wait on 0x4FCB, which reads
  memory). Confidence: confirmed by lockstep (press_a 1,500, story_duel 33,000, deck_save
  36,500 frames); the guard's reasoning is likely (read, not proved).
- Lifted instructions do not store the operand latches (`m_op`, `m_ea*`, `m_imm*`,
  `m_reg*`) or the PC as they go. The PC is stored before anything can see it (interrupt
  acceptance in `begin()`, a slice end in `end()`, re-dispatch). `cf2-verify` skips the
  latches for a readable build and says so. A handler that read a stale latch would
  differ; only illegal encodings can (a C0/D0/E0/F0-group prefix in mode 3 whose
  addressing byte the interpreter does not handle, e.g. low bits `10`, leaves `m_ea2` as
  it was). Confidence: likely.
- Readable output is not faster yet: the per-instruction `begin()`/`end()` remain.

### Edits outside the owned directories

- `CMakeLists.txt`: `include(src/recomp/recomp.cmake)` at the end.
- `src/cpu/tlcs900/tlcs900.h`: `template <int N> friend struct tlcs900_access;` in
  `tlcs900_device` and `tlcs900h_device`; `run_hook`/`run_hook_ctx` members.
- `src/cpu/tlcs900/tlcs900.cpp`: `run()` returns `run_hook()` when set; explicit template
  instantiations; header note.
- `src/cpu/tlcs900/tmp95c061.h/.cpp`: friend declaration; `recomp_quiet()` (appended by
  hand; `tools/vendor/adapt_tmp95c061.py` does not produce it).
- `third_party/mame/README.md`: change table.
- No edits to `src/ngpc/` or `src/apps/ngpc-run/`.

### Known limits

- The generated code assumes the cartridge bytes it was made from. `Runtime::attach()`
  checks the CRC-32 of the code range against the ROM in the machine and refuses a
  different ROM. Code that the game itself rewrote in flash would diverge (CF2 only
  programs its save blocks at 0x3F8000+, outside the code range).
- `[[clang::musttail]]` (or GCC 15 `[[gnu::musttail]]`) guarantees tail jumps between
  routines; MSVC has neither, so there tail jumps may grow the stack (64 MiB fiber stack).
- x86-64 and Windows fiber code are not run yet.
  - Update (2026-11-30): both run since: x86-64 natively in CI and on a Windows PC; Windows
    Fibers under Wine, on real Windows (MSYS2 GCC, full lockstep with the ROM) and with
    MSVC in CI (`cf2-fiber-test`, `recomp_synth`). See `docs/notes-platforms.md`.
- Only one recompiled CPU per fiber; any number of machines can each have a `Runtime`.

### Next steps

1. Feed `cf2-verify --write-entries` results into `config/runtime_functions.txt` (or keep
   passing `CF2_EXTRA_FUNCTIONS`) so the last ROM fallback (822 instructions in story_duel)
   disappears, and re-run on more recorded play.
2. Speed: inline the timer/A/D/DMA bookkeeping or batch more of it with event prediction
   (the `recomp_quiet` idea extended to memory accesses that cannot reach I/O), then
   structured control flow inside routines.
3. Run the x86-64 and Windows builds (CI) and lockstep there.
4. Phase 5: typed RAM structs and rewritten systems, each kept in lockstep with this
   generated code by `cf2-verify`.
