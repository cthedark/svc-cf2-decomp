# Disassembly notes

A dated evidence log for the Ghidra disassembly. Every entry names the method and a
confidence level (confirmed / likely / guess). Corrections go below the original entry;
nothing is deleted. Setup and tool versions are in `docs/environment.md`.

Addresses are CPU addresses (ROM file offset + 0x200000) unless marked "ROM offset".
"Static" means read from the Ghidra listing, not observed running.

## 2026-11-21

### Method

- Ghidra 12.1.4 headless, TLCS-900/H module `4679796` with two local SLEIGH fixes (`cc = T`
  branches made unconditional, 6-byte `ldx`), Neo Geo Pocket loader `88a637d` ported to the
  12.x API. Pipeline: `tools/ghidra/run_analysis.sh` (NgpcPrepare, auto-analysis, NgpcSeed,
  NgpcExport). Second opinion: ngdis v0.36 via `tools/ghidra/crosscheck_ngdis.py`.
- The pipeline is deterministic: three consecutive runs gave the same counts.

### Memory map

Method: the loader's blocks, checked by `NgpcPrepare.java` (headless log lists each block).
Confidence: confirmed (that this is how the project is set up); the hardware layout comes
from the loader and NGPC documentation, not checked against an emulator.

| Range | Block | Initialised | Notes |
|---|---|---|---|
| 0x000000-0x0000FF | IO_INTERNAL | no, volatile | TMP95C061 internal I/O (timers, ports, watchdog 0x6E/0x6F, Z80 control 0xB8/0xB9/0xBC). Loader names ~100 registers. |
| 0x000100-0x003FFF | RAM_RESERVED | no, volatile | unused / mirror area |
| 0x004000-0x006BFF | CPU_RAM | no | game work RAM |
| 0x006C00-0x006FFF | CPU_WORKSPACE | no | BIOS-owned system area; 0x6FB8-0x6FFF is the interrupt vector table (labelled `INT_VECTOR_TABLE`) |
| 0x007000-0x007FFF | APU_RAM | no | Z80 shared RAM (labelled `Z80_SHARED_RAM`) |
| 0x008000-0x00BFFF | VIDEO_RAM | no | K2GE registers 0x8000-0x87FF, sprites 0x8800, scroll maps 0x9000/0x9800, tile patterns 0xA000 |
| 0x200000-0x3FFFFF | ROM_CART | yes (the ROM) | 2 MiB cartridge flash; marked writable (the game writes save data through the BIOS) |
| 0xFF0000-0xFFFFFF | ROM_BIOS | **no** | BIOS not loaded. 0xFFFE00 = BIOS jump table (`BIOS_JUMP_TABLE`, 27 named entries), 0xFFFF00 = BIOS interrupt vectors |

The ROM has no references into the BIOS from instructions other than the jump-table read in
`bios_call` (below). Method: references into 0xFF0000-0xFFFFFF in the first run all came
from data, not instructions. Confidence: confirmed (static).

### Function count and how it was reached

Method: `config/functions.txt`, `work/ghidra/out/seed-log.txt`, `work/ghidra/out/summary.txt`.

- **3,595 functions** (3,589 in cartridge ROM). Confidence: confirmed as the tool result;
  likely an overcount by tens (see false positives) and an undercount of unreached code.
- By name: 1,581 `FUN_*` (found by flow), 1,782 `cont_*` (task continuations / stored code
  pointers), 141 `tbl_*` (call-table entries), 43 `thunk_*`, 29 `caseD_*` (switch cases that
  became functions), 17 `int_*` (interrupt handlers), `entry`, `bios_call`.
- Plain auto-analysis finds only 112 functions. The game's code is mostly reached through
  task continuation pointers, which flow analysis cannot follow. The seeding script brings
  this to 3,595 in two passes (pass 1: 20 rounds, ending at +1 function per round, so a few
  more chains may be one round short; pass 2 after address tables: 7 rounds).
- First attempt with the unpatched module and default analyzers: 660 functions. With the
  `cc = T` fix and default analyzers: 918 functions but ~40 KB of text decoded as code in
  0x2E0000-0x30FFFF. Both discarded.

Analyzer changes, each with the evidence that forced it:

- **Create Address Tables** off for the whole ROM, then run once over the code area only
  (0x200000-0x26FFFF). On the whole ROM it took the string pointer table at 0x2E0000 for a
  code table and disassembled the strings it points at (0x2E61A8-0x2FE248), producing 114
  junk functions in 0x2F0000-0x30FFFF and 23,947 consecutive `swi 7` (0xFF bytes) from
  0x2FE275. Confidence: confirmed (the junk cluster's entry points were all referenced from
  pointers at 0x2E3350, 0x2E38AC, ... and vanished with the change).
- **Non-Returning Functions - Discovered** off. It marked 0x207A09, 0x206842, 0x23A06E and
  0x22201E as non-returning although each ends in `ret` or a tail jump to a function that
  does; flow stopped after ~700 call sites (357 calls to 0x207A09 alone). After the change:
  0 non-returning functions and +66 functions. Confidence: confirmed.

### Code vs data regions

Method: `work/ghidra/out/coverage.txt` (instruction / defined-data / undefined bytes per
64 KiB). Confidence: likely for the boundaries; the content of the data regions is mostly a
guess.

| Range | Instruction bytes | Reading |
|---|---|---|
| 0x200000-0x25FFFF | 284,637 of 393,216 (72%) | main code. The ~104 KB not decoded here is embedded tables, unreached code, or both |
| 0x260000-0x26FFFF | 1,953 | small code island 0x26E822-0x26F01D (sound request queue at 0x5B54-0x5B65, called every VBlank via 0x26E959; guess); the rest is data |
| 0x270000-0x3FFFFF | ~100 (stray) | data: pointer tables at 0x27F000, the per-character/card records at 0x281020 (findings.md), the string table and strings 0x2E0000-0x2FE248, probably graphics and sound after that |

Total: 286,688 ROM bytes decoded as instructions (13.7% of the ROM).

### Boot and main loop

Method: static reading of the listing at `entry`. Confidence: confirmed for the control
flow; the purpose of each callee is a guess.

- `entry` 0x200040 disables interrupts (`ei 7`), selects register bank 0, calls 0x256866,
  calls BIOS CLOCKGEARSET (RB3 = 0, RC3 = 0: full speed), then copies 18 interrupt vectors
  from the ROM table at 0x200246 into 0x6FB8 (routine 0x2006C2, 18 dwords).
- It writes 0x4E to WDCR (0x6F) between steps all through the code, which is the watchdog
  clear.
- Before entering the loop it waits for the K2GE raster line (0x8009) to reach 0x98 (line
  152, start of VBlank) and enables interrupts (`ei 0`).
- **Main loop: 0x2000FB-0x200156.** It spins until byte 0x4FCB becomes 0, then calls
  0x20495B, 0x200195, 0x200876, 0x200158 (walks a task list at 0x4000), then calls the
  continuation stored at 0x4100 and the one at 0x4180, then 0x20AC46 (if 0x5AEF != 0),
  0x2023FC, 0x201692, a link-cable path when bit 5 of 0x62A0 is set (0x255CA9, 0x207DC0),
  increments the word at 0x4FFA (frame counter), sets 0x4FCB = 0xFF and loops.

### Task system

Method: static reading plus a byte scan. Confidence: likely.

- Tasks keep a resume address at offset 0 of their slot (XIZ points at the slot). A task
  stores its next step with `lda XIX,<addr>` + `ld (XIZ),XIX` and returns; the main loop (or
  the list walker at 0x200158) later calls `(XIZ)`. Bytes: `F2 aa bb cc 34 B6 64`.
- The idiom occurs 3,546 times, all in 0x200000-0x25FFFF; every target is a ROM code
  address. Seeding these targets added 841 functions directly and ~1,000 more through
  re-analysis. In 0x207FF5-0x208152, for example, a task is a chain of short
  steps: set a counter in the slot, store the next step, return; the next step counts down
  and returns until zero, then stores the step after it.
- A callback list at 0x50EA (up to 4 entries of pointer + 16-bit argument) is filled by
  0x2004D9 and run by 0x2004FD. Confidence: likely.

### Interrupt handlers

Method: `config/interrupt_handlers.txt` (NgpcSeed: direct stores to 0x6FB8-0x6FFF with the
value loaded from an immediate just before, plus the boot-time copy from 0x200246). Static
only: a handler written through a computed pointer would be missed.

Boot table at 0x200246: every slot except VBlank points at a `reti` stub (single 0x07 bytes
at 0x2004D2-0x2004D8). VBlank starts as 0x20028E. Confidence: confirmed.

| Slot | Handlers written | Reading |
|---|---|---|
| 0x6FCC VBlank | 0x20028E (boot; reinstalled by 0x20051C), 0x2003B7, 0x2003F0 | Steady state alternates: 0x2003B7 installs 0x2003F0 and 0x2003F0 installs 0x2003B7 (stores at 0x2003E5 and 0x2004C7). 0x2003F0 does the display work (copies RAM 0x4FF3-0x4FF9 into the K2GE window and scroll registers 0x8005, 0x8020-0x8021, 0x8032-0x8035) and clears 0x4FCB to release the main loop, only if the loop had finished. Both call 0x26E959 (probably the sound tick; guess) and check the BIOS power-off flag 0x6F85, calling SHUTDOWN if set. So game logic runs at most every second VBlank (30 Hz). Structure confirmed; 30 Hz likely (not timed). |
| 0x6FD4-0x6FE0 Timer0-3 | 0x2077B6 (`reti`) | reset to stubs by 0x207780-0x2077B1 and 0x2075B9/0x2075D0 |
| 0x6FD8 Timer1 | also 0x2445A4 | stops timers (TRUN 0x20 &= 0x8D) and writes 0x81 to the K2GE background colour register 0x8118, then `reti`: a one-shot raster colour change. Guess. |
| 0x6FF0-0x6FFC DMA0-3 end | 0x2077B6 (`reti`) | reset to stubs |
| 0x6FF8 DMA2 end | 0x208156 (`reti`), 0x20F12A, 0x20F158 (`reti`) | 0x20F12A is a real handler (reads 0x423A, pushes registers). Purpose unknown. |
| 0x6FFC DMA3 end | 0x208156, 0x2092F9, 0x2092FF (`reti`) | 0x2092F9 writes 0x6800 to 0x8032 (scroll plane 1 X/Y) then falls into `reti`: a mid-frame scroll split. Guess. |
| SWI3-6, RTC alarm, Z80, serial TX/RX, 0x6FEC | boot stubs only | no other writes found |

### BIOS calls

Method: `config/bios_calls.txt`. The game calls the BIOS two ways: `swi 1` with the call
number in RW3 (register W of bank 3), and its own wrapper `bios_call` at 0x25663E, which
switches to bank 3, enables interrupts for call 4, loads `(0xFFFE00 + 4*W)` and calls it.
NgpcSeed finds the constant put in RW3 (or in W/WA after `ldf 3`) before each site.
Confidence: confirmed for the mechanism (0x200048-0x200051 loads RB3/RC3/RW3 and does
`swi 1`; 0x25663E indexes 0xFFFE00); names from the loader's table.

| No. | Name | Sites |
|---|---|---|
| 0x00 | SHUTDOWN | 4 (VBlank handlers, 0x2569C6) |
| 0x01 | CLOCKGEARSET | 1 (boot) |
| 0x02 | RTCGET | 9 (0x204DDB-0x20540F, 0x256301) |
| 0x06 | FLASHWRITE | 7 (0x209FD8-0x20AC1D) |
| 0x10 | COMINIT | 1 |
| 0x11 | COMSENDSTART | 14 |
| 0x12 | COMRECEIVESTART | 5 |
| 0x13 | COMCREATEDATA | 20 |
| 0x14 | COMGETDATA | 6 |
| 0x15 | COMONRTS | 12 |
| 0x16 | COMOFFRTS | 17 (also once per VBlank in 0x2003F0) |
| 0x17 | COMSENDSTATUS | 19 |
| 0x18 | COMRECEIVESTATUS | 3 |
| 0x19 | COMCREATEBUFDATA | 4 |
| 0x1A | COMGETBUFDATA | 1 |
| ? | not a constant | 3 (0x25527D, 0x25537E, 0x25539E). 0x25527D sets W = 0x13 but switches banks in its caller, so it is likely COMCREATEDATA |

- Not used (no constant site found): INTLVSET (4), SYSFONTSET (5), FLASHALLERS (7), FLASHERS
  (8), ALARMSET/ALARMDOWNSET, FLASHPROTECT, GETMODESET. An HLE BIOS for phase 1 needs at
  least the calls in the table. Confidence: likely (a call number computed at run time would
  be missed; run-time logging should confirm).
- The serial/link calls (0x10-0x1A) sit almost all in 0x253800-0x2563FF, which is the link
  code. This bears on the plan's open question about Vs. Net. Confidence: likely.
- Save data: the FLASHWRITE site at 0x20A23A writes 1 block of 256 bytes from RAM 0x64D6 to
  cartridge offset 0x1FA000 in bank 0 (CPU 0x3FA000). Confidence: likely (register setup read
  statically); the other six sites were not decoded.
- 0x256694 copies 0x62 bytes from ROM 0x256804 to RAM 0x6E00 and calls 0x6E00 (0x2566AA),
  after reading the flash type bytes at 0x6C58/0x6C59 and sometimes setting XIX = 0x800000
  (a second flash chip). Code run from RAM while the cartridge flash is busy. Confidence:
  likely for the copy-and-call, guess for the purpose. Ghidra shows a 1-byte placeholder
  function at 0x6E00 because RAM is not initialised; the code itself is at 0x256804.

### Text: string pointer table and lookup

Method: byte search for references, then static reading. Confidence: confirmed for the
lookup routine and table shape; the role of the callers is likely.

- No instruction refers to 0x2E0FBC. It is entry 0x3EF of one big table at **0x2E0000**:
  6,250 four-byte slots (to 0x2E61A7), 3,206 pointers and 3,044 empty slots (0xFFFFFFFF). The
  strings start right after the table at 0x2E61A8 and run to about 0x2FE248. The run of
  slots ends exactly where the first string begins, which is why I read the table end there.
- **0x2067FF** is the lookup: string id in WA, returns the string pointer in XDE as
  `*(0x2E0000 + 4 * id)`. Its `add XDE,0x2e0000` at 0x206806 is the only decoded instruction
  with an operand in 0x2E0000-0x2E1FFF (`work/ghidra/out/text_table_refs.txt`).
- Its 8 callers are the entry points of the text system: 0x205764 and 0x205813 (in
  `cont_20573D`, which stores text state at 0x412A-0x4132 and tests whether the first byte is
  control code 0x08), 0x205FDD, 0x2064DF, 0x206540, 0x206AE4, 0x206B0D, 0x247786.
- The English patch rewrites table slots in place (findings.md), so drawing code never
  needs to change for relocated strings; longer strings still need layout work.

### Indirect branches

Method: `config/indirect_branches.txt`. Confidence: confirmed as counts.

- 104 computed jumps (46 with targets resolved), 65 computed calls (37 resolved), 51 `swi`.
- Resolved: decompiler switch tables (16-bit offset tables, `ld BC,(Xr+BC)` / `add Xr,XBC`
  / `jp Xr`) and 32-bit pointer tables found by NgpcSeed (1-48 entries each, e.g. 0x204B5D
  with 48 call targets; list in `work/ghidra/out/seed-log.txt`).
- Unresolved, by kind: task dispatch through `(XIZ)` (main loop 0x200116/0x20011E, list
  walker 0x200180), the callback list (0x20050F), tasks resuming a saved address from
  `(XIZ+0x30)` (0x2257AE and 15 like it), and handlers read from RAM tables. These need
  run-time traces (phase 1 interpreter) to resolve.
- Some switch tables look over-long: 255 targets at 0x21BC12, 191 at 0x221B96. The
  decompiler may have run past the end of the table; `caseD_79` at 0x22C5E7 decodes data.
  Confidence: likely.

### Cross-check against ngdis

Method: `tools/ghidra/crosscheck_ngdis.py` (one ngdis linear sweep of 0x200000-0x26FFFF,
compared at every address where both start an instruction). Confidence: confirmed.

- 90,852 instruction starts compared. Lengths agree on all but 3.
- The 3 length differences are `ret cc,(mem)` forms (0x209300, 0x23C174, 0x23CA68) that the
  Ghidra module accepts and ngdis rejects. All three are in bytes after a `reti` or in data.
- Before the LDX patch, 6 more differed: `ldx` at 0x247262-0x24729A is 6 bytes in ngdis and
  MAME, 3 in upstream's module.
- 497 same-length mnemonic differences are spelling: ngdis adds a size suffix (`cpw`, `subw`,
  `andw`, `orw`, `addw`: 433) or drops one (`cpi`/`cpir` for `cpiw`/`cpirw`: 2). ngdis prints
  `?????` for opcodes 0x01 (`normal`, 47) and 0x04 (`max`, 14), which only exist on the
  TLCS-900/L, not the 900/H. Those 61 sites mark data that Ghidra decoded as code.
- One real disagreement: 0x242BD1 is `pushw` in Ghidra and `pop` in ngdis; it lies in a data
  table, so it was not chased.

### Known false positives and gaps

- 6 functions in RAM (0x1DCD, 0x214C, 0x2F01, 0x414C, 0x504C, 0x6E00). 0x6E00 is the real
  RAM routine above. The other five are calls from mis-decoded bytes (for example inside the
  over-long switch at 0x22E4F7). Confidence: likely.
- 165 error bookmarks remain: 90 conflicting-instruction flows, 62 undecodable bytes, 10
  flows into uninitialised memory, 2 into non-existent memory, 1 into data. Each marks a spot
  where code and data overlap or flow ran into data.
- `cont_*` functions come from a heuristic (stored ROM address + valid-subroutine check).
  Some are data: `cont_209300` decodes as `ret PO/NOV,...` after a `reti`. 387 stored code
  pointers were rejected (`config/code_pointers.txt`), mostly string and table addresses.
- 22 function starts found only in the first (junk-heavy) run are not code now (for
  example 0x22076E, 0x2208B9, 0x228A20). Not checked whether they are real code reached only
  by an unresolved branch.

### Next steps

1. Run the ROM in a tracing emulator (ares or MAME) through boot, menus and a duel, record
   executed PCs, and diff them against `config/functions.txt`. This resolves the task
   dispatch and RAM-table branches and finds unreached code in the ~104 KB gap.
2. Trim over-long switch tables (stop at the first target that is not code or lands in
   another table) and drop the `caseD_*`/`cont_*` functions that only data reached.
3. Name the main systems from the anchors above: string lookup 0x2067FF and its callers,
   VBlank display update 0x2003F0, task list walker 0x200158, link code 0x253800-0x2563FF,
   save routines around 0x209FD8-0x20AC1D, sound queue 0x26E8BD/0x26E959.
4. Decode the text encoding using the 0x2E0000 table and 0x2067FF's callers.
