# Readable game code notes (Phase 5)

A dated evidence log for `src/game/` (readable C++ that replaces ROM routines), the
override mechanism that runs it (`src/recomp_rt/override.*`, the entry checks
`src/recomp/main.cpp` emits) and the two tools that verify it (`src/apps/cf2-fntest/`,
`src/apps/cf2-gamecheck/`). Each claim gives the method and a confidence:
**confirmed** (checked by running it), **likely** (follows from reading the code, not
separately tested), **guess** (chosen, not checked). Corrections go below the original
claim; nothing is deleted. Addresses are CPU addresses.

## 2026-11-21

### Build and run

```
cmake -S . -B work/build-game -DCMAKE_PREFIX_PATH=/opt/homebrew           # cf2-fntest (no ROM needed)
cmake -S . -B work/build-game-recomp -DCMAKE_PREFIX_PATH=/opt/homebrew -DCF2_ROM=work/cf2.ngc
./work/build-game/cf2-fntest --rom ROM --input tests/inputs/story_duel.txt [--routines LIST] [--synthetic]
./work/build-game-recomp/cf2-gamecheck --rom ROM --input tests/inputs/story_duel.txt --game all [--poison]
CF2_GAME=all ./work/build-game-recomp/cf2 --rom ROM          # play with the readable routines
cf2-fntest --list                                             # the routine table
```

`tools/game/verify_all.sh` runs both checks over every `tests/inputs` script (saves from
`tools/game/run_cov.sh`).

### Override mechanism

- A readable routine is registered for a ROM routine entry (`cf2::game::Routine`:
  address, name, group, a register shim, and the register bits it may leave
  different). The runtime gets them as `cf2rt::Override` (address, name,
  `int run(Cpu&, data)` returning the CPU states to charge) through
  `cf2rt::use_game_code(runtime, "text,card" | "all" | names | addresses, poison)`
  or the `CF2_GAME` environment variable read by `Runtime::attach()` (for `cf2`,
  which has no flag). Nothing is installed by default. Method: code. Confidence:
  confirmed (`cf2-verify` keeps lockstep with none installed, below).
- Where it hooks: `cf2-recomp` now emits, at the label of every instruction whose
  address is a routine entry (in any routine body, since a routine body can contain
  another routine's entry when that entry was found later), and before its `begin()`:
  `if (ov_on) switch (ov_enter(c, addr)) { 1: return; 2: goto unwound; }`. So the
  override runs however control arrives: a call, a tail jump, a dispatch by PC, the
  interpreter fallback handing over, or a loop jumping back to the entry. In readable
  builds a fast block no longer runs across a routine entry. Method: code
  (`emit_insn`, the block builder). Confidence: confirmed in both modes: a
  `CF2_READABLE=ON` build keeps lockstep (`cf2-verify`, `story_duel`, 12,000 frames)
  and passes `cf2-gamecheck --game all --poison` on `story_duel` (47,353 ticks) and
  `reload` (3,259 ticks).
- `ov_enter`: finds the override (a per-address index; one byte test when none is
  installed); runs the entry instruction's `begin()` (interrupt check, so an
  interrupt taken here runs first exactly as for the ROM code, then the entry
  re-dispatches); calls the shim on the current-bank registers, XIX/XIY/XIZ, XSP and F,
  with memory through the CPU's own `read_byte`/`write_byte`; does the routine's
  `RET` (pops the 32-bit PC); then lets the charged CPU states pass as idle steps at
  the return address in chunks of 16 states, each of which may take an interrupt.
  Timers, micro-DMA and the cycle budget therefore keep running and the machine can
  yield in the middle. Method: code. Confidence: confirmed by the game-level check.
- Each routine estimates its own cost (`Bus::charge`), calibrated against the ROM
  routine's measured states per entry (`cf2-fntest` prints both). Over all scripts the
  charge is within 0.7-29% of the ROM's mean per routine (table below). Lag frames
  ("busy VBlanks") are the same count with and without overrides in all nine scripts.
  Confidence: confirmed (measurement).
- `cf2-verify` is unchanged and still checks lockstep with no overrides:
  `story_duel`, 47,362 frames, LOCKSTEP OK, after the generator change and the new
  runtime entry list. Method: `cf2-verify` in `work/build-game-recomp`. Confidence:
  confirmed.

### Verification design

Hand-written code is not cycle-exact, so it is checked in two ways.

1. **Function level (`cf2-fntest`).** The script runs on the interpreter with a trace
   hook. Every time the next instruction is the entry of a selected routine (the same
   arrivals that trigger the override), the tool snapshots all CPU registers, work
   RAM 0x4000-0x7FFF and K2GE 0x8000-0xBFFF, then from that snapshot runs (a) the ROM
   routine on a second interpreter machine with SR IFF = 7 (no interrupts) until the
   stack pointer rises above the entry SP, counting its states, and (b) the readable
   routine on a flat bus holding the ROM and a copy of the snapshot, followed by the
   RET. It compares the current-bank registers, XIX/XIY/XIZ, XSP, the return PC and F,
   masked only by the routine's declared unused bits; that the ROM routine left the
   other banks and SR's high byte alone; and every RAM/VRAM byte except the dead
   stack the ROM routine used (from its lowest SP to the entry SP). Any access of the
   readable routine outside ROM/RAM/VRAM fails the entry. The live run carries on
   untouched.
2. **Synthetic cases (`cf2-fntest --synthetic`).** From the first captured
   `text.draw_text` state: 25 strings covering every control and insert code
   (line breaks, two-byte glyphs, 0F, speaker 08, 2 and 3 choices, yes/no with either
   cursor, menus including an item outside the area, names, card names, RAM string,
   main-table strings, 3300+/3400+ strings, 16- and 24-bit numbers, inserts with no
   argument left, 1A-1F, full areas) x 4 area shapes x 3 colour pairs x both window
   layouts x both prompt layouts x row 0 empty or not, for `draw_text`, `draw_plain`
   and `draw_name`; every card number 0-424 for the card routines and the card-name
   routines; every text id 0-6249; every glyph 0-0x2EF in 3 colour pairs. Numbers are
   left out of areas under 8 tiles (the ROM crashes there, see below).
   A mutation check (`work/game/mutate.py`) applies 11 one-line bugs to `src/game/`
   one at a time: 9 are caught; the 2 missed ones cannot show with the ROM's data
   (no card slot is empty; no rarity is above 4). Confidence: confirmed.
3. **Game level (`cf2-gamecheck`).** Two recompiled machines: A with generated code
   only and the script keyed by frame; B with the selected routines and the pad keyed
   to the game's frame counter (word 0x4FFA): at every VBlank B gets the pad A had at
   the VBlank that released A's main loop for the same tick. Both pin the six
   raster/RTC reads that seed the random numbers (`docs/notes-coverage.md`), so the
   game depends only on ticks. At the first idle VBlank of every tick (0x4FCB = 0xFF)
   it compares work RAM 0x4000-0x6FFF, K2GE 0x8000-0xBFFF and the picture; at the end,
   the save flash 0x3F8000-0x3FFFFF; and it reports each script mark by tick. Not
   compared, as timing only: 0x6800-0x6BFF (the stack: at an idle VBlank the main
   loop waits with SP = 0x6C00, so everything below is dead or the frame of an
   interrupt that came at another instruction of the wait loop; seen at ticks 16-97
   of the title, where the DAC sample interrupt's frame held 0x2000FB in one run and
   0x200100 in the other), 0x6E8C-0x6E91 (DAC sample pointer and count, advanced by
   timer 2, `docs/notes-coverage.md`) and 0x4FED ("VBlank handler busy", 0xFF only
   when a handler overran into the next VBlank; seen once at tick 5,250 when B lagged
   one frame). A picture that differs on one tick with identical RAM and VRAM is
   counted as tearing (the picture is drawn line by line while the game writes VRAM;
   the one case looked at differs in one line, 30, at tick 4,942) and not as a
   difference; two such ticks in a row would count. `--poison` gives every declared
   unused register bit a pseudo-random value after each routine, so a caller that did
   read one would change the game. Method: code; the masks from the first runs.
   Confidence: confirmed (a run with no routines installed compares equal too).

### Results (all nine `tests/inputs` scripts, 2026-11-21)

Method: `tools/game/verify_all.sh` (`cf2-fntest` per script, `--synthetic` on
`reload`; `cf2-gamecheck --game all --poison` per script). Confidence: confirmed.

| Routine | Address | Captured entries | Passed | Synthetic cases | ROM states/entry | Charged/entry |
|---|---|---|---|---|---|---|
| text.string_address | 0x2067FF | 4,104 | all | 6,250 | 30.0 | 29.0 |
| text.draw_glyph | 0x2459CC | 95,933 | all | 2,256 | 212.1 | 213.5 |
| text.next_arg | 0x206882 | 209,063 | all | - | 21.4 | 20.5 |
| text.draw_text | 0x205FE2 | 4,435 | all | 2,184 | 2,517.2 | 2,423.7 |
| text.draw_text_id | 0x205FDD | 825 | all | - | 5,302.9 | 5,227.5 |
| text.draw_plain | 0x206425 | 249 | all | 2,184 | 335.4 | 239.7 |
| text.draw_name | 0x206589 | 19,769 | all | 2,184 | 1,145.1 | 1,134.5 |
| text.draw_card_name | 0x206651 | 2,791 | all | 425 | 1,855.9 | 1,752.8 |
| text.draw_card_ability | 0x206686 | 28 | all | 425 | 1,027.3 | 855.0 |
| text.draw_player_name | 0x2066B7 | 528 | all | - | 4,829.4 | 4,800.0 |
| text.draw_opponent_name | 0x2066E1 | 282 | all | - | 2,732.0 | 2,658.7 |
| card.record | 0x2518B1 | 317 | all | 425 | 29.0 | 30.0 |
| card.record_b | 0x24CD53 | 0 | - | 425 | - | - |
| card.record_or_first | 0x2183CD | 3,996 | all | 425 | 51.0 | 50.0 |
| card.rarity2 | 0x211D6F | 0 | - | 425 | - | - |
| card.rarity | 0x211D83 | 0 | - | 425 | - | - |

Game level, all routines installed and poisoned: every script compares equal at every
tick (story_duel 47,353 ticks, deck_save 51,027, reload 3,259, tutorial 8,923,
capcom_duel 47,513, free_battle_win 39,915, glossary_options 10,286, world_map
15,788, story_duel2 41,211), the save flash is the same at the end of each, and the
busy-VBlank count is the same in A and B. Single-tick picture tearing: 10 ticks in
total (1, 3, 0, 0, 1, 5, 0, 0, 0).

### What each rewritten routine does

All facts below come from reading the disassembly (`ngpc-run --dasm`) and are
confirmed by the function-level check unless marked otherwise.

- **0x2067FF string lookup.** WA = text id; XDE = the u32 at 0x2E0000 + 4 * id
  (16-bit id, no range check, 0xFFFFFFFF for an empty slot). Only XDE and F change.
  Its 8 static callers all overwrite F before reading it (`work/game/callers.py`).
- **0x2459CC glyph.** BC = glyph number, W = paper colour, A = ink colour (2 bits
  each, masked with 0x0303), XIX = destination. Copies the 16 bytes of the glyph at
  0x28D00C + 16n into the tile, replacing every pixel whose colour has bit 1 set (2,
  3: ink) by A and every other pixel (0, 1: paper) by W. With W = 1, A = 3 (the font's
  own colours) it copies the bytes unchanged by a block move instead, which keeps
  pixels of colour 0 and 2 as they are. The glyph address is computed as 16n in 16
  bits and added signed (only matters for n >= 0x800). Leaves XIX +16, XIY at the
  glyph's end, WA masked; copy: BC = 0, F = Z; recolour: C = 0, B = colour of the last
  row's first pixel << 6, DE = the last row, F from the final `rlc 2,WA`. The shim
  reproduces all of it (51 call sites, several of which keep using these registers).
- **0x206882 next insert argument.** Arguments live in a ring of 8 words at RAM
  0x4140, read offset (bytes) at 0x4118, count at 0x411C. With count 0: carry clear,
  nothing changes. Else XWA = the word at 0x4140 + offset (computed in 16 bits; XWA's
  upper half becomes 0), count - 1, offset = (offset + 2) & 15, carry set. Its 12
  callers read only the carry.
- **0x205FE2 text renderer** (0x205FDD = string lookup then the same). In: XDE =
  string, BC & 0x1FF = first tile of the area, H = capacity (tiles), L = row width,
  QW/QA = paper/ink. The area's tiles are consecutive, one glyph per tile, rows of L
  tiles. It walks the string: glyph bytes (0x20-0xFF, 0x0F, and 01-07 xx as glyph
  0x100*page + xx) go to the next tile; `0B` pads the row (the column is first reduced
  modulo the row width; a break at column 0 leaves a whole empty row); `08 xx` skips
  the speaker byte; `10`-`1F` insert something (below); `0C`/`0D` draw the fixed
  yes/no label from tile 10 + one or two window rows (by 0x4158) and set the cursor
  variables; `09`/`0A` draw the next 2/3 lines as choices from tile 12 (+ one row for a
  2-choice list when row 0 already has text), recording each label width + 2 in
  0x4125/0x4121/0x4120; `0E` draws a menu record (header {count, cursor, c, 0B}, items
  {x, y, 4 movement bytes, label, 0B}) into an area of 2 or 4 window rows, recording
  the rightmost column per row. After each glyph or insert it stops when the area is
  full. Out: XDE = where the text goes on; A = 0 end of string, 1 full exactly at a
  line break (W = tiles used before the break), 2 yes/no, 3 choices or menu (W = window
  row width 0x415C), 0xFF full with text left (W = tiles used); XHL = {capacity, row
  width, column, count} as left (menus overwrite the row width with their area, labels
  the capacity); BC, XIX, XIY, XIZ restored. Quirk: the prompt and choice paths load a
  ROM pointer into XBC and restore only BC, so QBC becomes 0x0020 after `09 0A 0C 0D`.
  A full area right at the string's end returns XDE pointing at the 00, not past it.
- **Insert codes** (table at 0x206062, 16 handlers): `10`/`11` the names at RAM
  0x42C0/0x42C8 (no argument); `12`/`13` the card's name (+0x00) / ability name (+0x10)
  of card = argument; `14` the string at RAM address = argument; `15` main-table string
  = argument; `16`/`17` string 3300/3400 + (argument & 0xFF); `18` the argument as a
  decimal number without leading zeros; `19` a 24-bit number given as two arguments
  (low word first, then high word; only the low 8 bits of the high word count); `1A`-
  `1F` nothing. Inserted strings are drawn by 0x206589: 01-07 are two-byte glyphs,
  `10` inserts the player name, every other byte is a glyph (so `0B` does not break a
  line inside an insert).
- **0x206589 name drawer**, on the renderer's registers (XIZ = source, XIX = dest,
  H/L/QH, QWA colours): returns A = 0 or 0xFF like the renderer. Its callers restore or
  overwrite the glyph routine's scratch values it leaves (W, BC, DE, XIY), so those are
  declared unused (checked with `--poison`).
- **0x206651 / 0x206686 / 0x2066B7 / 0x2066E1**: draw a card's name, a card's ability
  name, the player's name, the opponent's name from tile BC with room for H tiles; W =
  tiles drawn, A = status, every other register kept. 0x2066E1 jumps into 0x2066B7.
- **0x206425 plain renderer**: like 0x205FE2 with no control codes: every byte but 00
  and 01-07 xx is a glyph.
- **Card record accessors**: 0x2518B1 and 0x24CD53 (two copies): WA = card -> XHL =
  record address (`lda XHL,0x280000; add WA,WA; add WA,WA; ld XHL,(XHL+WA)`, so WA is
  left multiplied by 4); 0x2183CD: the same with WA kept, and card 1's record for an
  empty slot (0xFFFFFFFF; no slot is empty in the data); 0x211D6F: B = rarity & 3,
  XWA = record; 0x211D83: B = rarity clamped to 4, XWA = record. 0x24CD53, 0x211D6F and
  0x211D83 are never reached by the scripts (checked by synthetic cases only).
  Most card-record reads in the ROM are inlined (`sll 2; add X,0x280000; ld X,(X)` at
  14 more places, `work/game/findconst.py 280000`), not calls of these.
- RAM named in `src/game/text_render.h` (`TextWindow`, `TextArgs`): 0x4118 argument
  read offset, 0x411C argument count, 0x4120/0x4121/0x4125 widest text in window rows
  0/1/2, 0x412A second yes/no layout, 0x4140 argument ring, 0x4158 window layout (2 =
  menus use 2 window rows and the yes/no prompt sits one row down; other = 4 rows, two
  down; meaning beyond that is a guess), 0x415C window row width, 0x4168 choice count,
  0x416A initial cursor, 0x416C header byte c (meaning unknown), 0x416D bit 7 keep the
  cursor / bit 0 a menu is up, 0x4174 the item records, 0x4178 item offsets. Method:
  disassembly of every use in the renderer. Confidence: confirmed for what the renderer
  does with them; the names describe that use only.

### ROM bugs found (not reproduced)

- Number inserts (`18`/`19`) that fill the area before their last digit: the handler
  at 0x206635 returns with `ret` while 14 bytes it pushed are still on the stack, so it
  returns to a pushed register value. No script reaches it; the readable code stops
  drawing instead. Method: disassembly (0x2065E6-0x206646). Confidence: likely.
- Codes `08`-`0F` (except `0B`) inside a choice or menu label make 0x2063A4 jump
  through the insert table with a negative index (0x206042-0x20605E, code bytes, not
  pointers). No text has them; the readable code skips them. Confidence: likely.

### Localisation hook points (not built)

1. `text::string_address(bus, id)`: every caller gets text by id here (8 call sites,
   plus the insert codes `15`-`17`). A language pack can map ids to its own strings.
   Strings must stay in emulated memory while the dialogue code (cont_20573D,
   0x205875) still walks bytes itself; an overlay region outside the cartridge (for
   example 0x800000+, the second flash chip's space, unused by CF2) would hold them.
2. The renderer's byte decoder (`Renderer::text`, `glyph_of`): replacing it with a
   UTF-8 reader that maps code points to glyph numbers is the place for another
   encoding. Control codes would stay as they are.
3. `text::draw_glyph`: glyph number -> 2bpp tile. A larger Latin/Hangul font (more
   than 752 glyphs, or proportional glyphs packed two per tile) plugs in here.
4. Inserted names and numbers (`Renderer::insert`, `name`, `number`), the card names
   at record +0x00/+0x10 (`cards::NAME`, `ABILITY_NAME`), and the fixed yes/no label
   at 0x206199/0x2061A7 all go through 1-3, so translated card data and labels follow.
5. Layout: one tile per glyph and fixed menu columns (tile 10/12, `area - pos`) are
   the limits longer strings will hit; the window variables above are where they live.

### Corrections to other notes

- `docs/formats.md` (Text, Encoding) calls code `19` "insert a decimal number with a
  second argument (probably width or padding; guess)". It is a 24-bit number given as
  two arguments, low word then high word (0x2065D1-0x2065E6: the second argument goes
  to QWA, so XWA = high << 16 | low, then 0x2005A8 converts the low 24 bits to BCD).
  Confirmed by synthetic cases (`0x5678, 0x0012` draws 1201784).
- `docs/formats.md` names the renderer 0x205FF1; its entry is 0x205FE2 (0x205FF1 is
  inside it; 0x205FDD is the entry that takes a text id). Confirmed (disassembly,
  coverage targets).

### Next steps

1. More systems: the dialogue typewriter tasks (cont_20573D, 0x205875) and the window
   code that sets 0x4158/0x415C, then the card list screens; each under both checks.
2. Run the full script set in a `CF2_READABLE=ON` build (two scripts were run).
3. Teach `cf2-gamecheck` to take a pad keyed by tick from a file, so the reference run
   can come from the interpreter or Mednafen.

## 2026-11-22

Game worker, wave 4: the dialogue box, the task scheduler, the display queue
and the first card list cells. Addresses are CPU addresses; "the trace" means
`ngpc-run --trace` of the named script and frames.

### New mechanism: ROM calls from readable code (`Bus::call_rom`, `src/game/rom.h`)

- Readable code can call a ROM routine that has no readable version yet:
  `Bus::call_rom(addr, regs)` runs it as a call instruction would (return address
  pushed below the given XSP, registers in and out). In the runtime
  (`override.cpp`, `tlcs900_access<20>::call_rom`) it is an emulated call
  (`R::call`): generated code or the interpreter, interrupts, timers and the
  cycle budget included, so the callee may yield mid-way like any code. In
  `cf2-fntest` (`FlatBus::call_rom`) it runs on the scratch interpreter from the
  flat bus's memory, interrupts masked, and the memory and other register banks
  come back. `src/game/rom.h` names every routine called this way (sound,
  music, window palettes, window open/close animation task, window frame and
  erase commands). Method: code; confidence: confirmed by both checks below.
- Limit (cf2-fntest only): the scratch machine has already run the ROM routine
  when the readable routine's ROM calls run on it, and only RAM/VRAM and
  registers are restored, not state outside RAM (HLE BIOS, flash chip state).
  A ROM call whose result depends on that state can differ in the function-level
  check only. Seen for `task.run_list` (1-5 entries per script, all in BIOS/flash
  bytes 0x6C28, 0x6E94, 0x4288, 0x64C3, 0x6557-0x6565 or flash addresses in
  registers); the game-level check of the same routine is "same game".
  Confidence: confirmed (observation), the cause likely (reading).
- Unwinding: `R::call` throws `Unwind` past `max_depth` (4096) nested calls; that
  would abandon an override half-way. The depth at the ROM calls made here is
  small (main loop + one task). Confidence: likely.

### New mechanism: override checks inside routines (`--hooks`, `src/game/hooks.txt`)

- Task steps are continuation addresses that the ROM also reaches by falling
  through or jumping inside a routine (e.g. 0x205998 stores 0x20599F as the next
  step and falls into it). The generator only emitted the override check at
  routine entries, so `cf2-recomp` got `--hooks FILE` (the check is emitted at
  those instruction labels too, and fast blocks break there) and `recomp.cmake`
  passes `src/game/hooks.txt`. `Runtime::set_overrides` now accepts any
  instruction start. An override at a label reached by fall-through runs from
  there to the step's RET and returns from the enclosing C++ frame, which is what
  the ROM does from that label. Method: code, generated output checked
  (`L_20599F` has the check). Confidence: confirmed by both checks.
- Edits outside owned files for this: `src/recomp/main.cpp` (option, `hooks`
  set, two `is_entry` uses -> `has_ov_check`, usage text), `src/recomp/recomp.cmake`
  (`--hooks`, the new sources). No change to generated code without the file.

### Registers leak from tick to tick (finding, and what the checks do about it)

- The main loop and most code set only the registers they use, so the registers a
  task step leaves flow on: into the 0x4180 slot task, `0x20AC46`, the next
  tick's code and the task list. Some ROM code reads such leftovers:
  1. The task list set-up 0x202650 ends with `ld (0x4080),XDE` (0x20270D): the
     resume address of fixed task slot 0x4080 becomes whatever XDE was. Slot
     0x4080 is only called (0x208029) after one of 0x20514F/0x2051C9/0x20521C/
     0x20526F/0x205359 stores a real step there: over all nine scripts its call
     targets are 0x20D09F and 0x20D0AB only (coverage `T` records from
     0x20802F). A dead store (ROM bug, harmless). Confidence: confirmed (code +
     coverage).
  2. Poisoning only XHL of `dialogue.idle` changes the game in `tutorial` from
     tick 3,686 on (`CF2_POISON_REGS=xhl`, a diagnostic added to override.cpp).
     The idle step with no text (the common case) leaves XHL as the ROM does
     (unchanged), so unpoisoned runs are unaffected. The reader was not found:
     `work/game2/stale.py` (a trace dataflow scan for reads of leftover
     registers after the 0x4100 step) finds none in frames 3,670-3,690, and XHL
     is overwritten every tick by 0x200876. Confidence: confirmed that poisoning
     changes the game; reader unknown.
- The readable dialogue steps leave the entry registers instead of the
  path-dependent values the ROM leaves. Their table entries therefore mark all
  registers but XIZ as unused (not compared by `cf2-fntest`) and as
  `dead_store` (a new `Routine` field: not poisoned by `cf2-gamecheck`), and
  `cf2-gamecheck` counts, but does not fail, differences in 0x4080-0x4083 (it
  prints "dead-store bytes ... differ at N ticks"). The unpoisoned game-level
  check is what shows that the leftovers do not change the game in the nine
  scripts. Open issue: make the steps leave the ROM's registers.
- The task walker and the card list cells, by contrast, reproduce every register
  exactly (they pass registers on by design), checked with no mask.

### The dialogue box (`src/game/dialogue.*`, shims `routines_dialogue.cpp`)

All from the disassembly of 0x205596-0x205FD6 and 0x20680F-0x2068F4
(`ngpc-run --dasm`), confirmed by the checks unless marked.

- It is one task in the fixed slot 0x4100 (XIZ = 0x4100), which the main loop
  calls every tick before slot 0x4180. Its variables are 0x4100-0x417F
  (`dialogue::Vars` names every one the code uses; `text::TextWindow` names the
  renderer's view of the same bytes). The steps (continuation addresses) are the
  `dialogue::Step` enum.
- API: 0x20680F say(id): pushes the id into the argument ring 0x4140 (write
  offset 0x411A, count 0x411C, at most 8; the same ring the insert codes read),
  mode 0x4114 = default 0x4152, answer 0x4151 = 0, 0x416D = 0, carry = queued.
  0x206842 say(id, QA): each of the mode fields 0-1, 2-3, 4-5 that is 0 in QA
  takes the default's; bits 6-7 come from QA only. 0x2068A4/0x2068BA: carry = an
  answer is in, Z = it is 1 / 2. 0x20570A: if a text is up, drop the queued ids
  and jump the task to CLOSE (keeps XIX: its callers `jp (XIX)` next).
  0x2068D0/0x2068DA (set/get the cursor) have no callers (byte search): dead
  code, not listed.
- Mode byte 0x4114 (per text): bits 0-1 open (0/2 frame command at once, 1 no
  frame - only clear the text rows, 3 the open animation task 0x20693A and wait
  for it to write 0xFF to 0x410E); bits 2-3 close (4 keep the window and do not
  wait at the end, 0x0C close animation, else erase command 0x200F0A); bits 4-5
  reveal (0x20: 1 tile per frame, 0x10: whole page at once and no B
  fast-forward, else 1 tile per 4 frames); bits 6-7 wait (0x80: per page, wait
  for A/B with no arrow and no fast-forward; 0x40: at the end of the text, blink
  the arrow while waiting). The open sound 0x4009 plays only when the mode is the
  default mode. Confidence: confirmed for the code paths; the names are mine.
- A text: `idle` takes an id (0x20573D), sets "box open" 0x4150 bit 7, resets the
  speaker state (0x4132/0x4133 = 0xFF, 0x412A-0x4130), opens the window, then
  `begin_text` (0x20580F) / `new_page` (0x205825): scans the page for `08 xx`
  before its first glyph (0x205FB3; speaker 0x4132), blanks the text tiles
  (0x2067D5: glyph 0x40 into 0x415D tiles from tile 10), and if the speaker
  changed draws the name label's border on the map. `page` (0x205875) draws up
  to `rows` (0x4158: 2 or 3) rows with one renderer call per row (each row a
  text area of 0x415C = 18 tiles at tile 10 + 18 * row), records the tiles used
  per row in 0x4120/0x4121/0x4125 (the renderer's own width variables), draws
  the speaker's name label (0x206512: tiles 0x40-0x4F = left cap, name string
  3000 + speaker, right cap; 8 tiles shown on the map; speaker 0x80 = no name)
  and starts the reveal. Reveal (0x20599F/0x2059E0/0x205A2D, tile step 0x205EE8):
  one map cell per `reveal_speed` frames through display command FILL_RUN, rows
  2 map rows apart. Then `after_page` (0x205A8D): a prompt goes to the cursor
  steps; else wait for A/B (0x205ADC: the arrow at column 17 of the window's
  bottom edge blinks 16/16 frames; B held 7 frames fast-forwards), clear the
  rows and the arrow (0x205B09), and go on with the text or the next queued id.
  When the text ends and no id is queued: wait (0x205BBA/0x205BC9), close
  (0x205BD9), back to idle (0x205C3B).
- Prompts (0x205C58-0x205E49): the cursor tile 5 blinks 16/16 frames one cell
  left of the item's label (`x - 1`, `2 * y` map rows down); the pad (0x4FDD,
  lowest pressed direction) moves along the item record's up/down/left/right
  bytes; A answers; B depends on the header byte c (0x416C): 0 moves like the
  pad, 1 answers "no" (2), 2 with B held sets 0x4150 bit 4, 0x10+ chooses item
  c - 0x10. Yes/no answers are cursor + 1; choice lists and menus (0x416D low
  nibble 1, set by the renderer) answer 1 and the caller reads the cursor 0x416A.
  16 frames later the cursor goes and the next queued id is shown, or the box
  closes.
- Window set-up: 0x205596 clears 0x4100-0x417F, sets the defaults (style 1,
  window position 0x0E00, text offset (1, 1), row width 18) and installs START
  (0x205728: music 2, sound 0x8085, then IDLE). 0x2055E9: default mode from the
  byte table 0x205692 by style 0x4153; window kind 0x4154 low nibble = plane 2,
  high nibble = 3 rows (pos (0, 13), size 20 x 8, text offset (1, 2), 54 tiles)
  else 2 rows (pos (0, 14), size 20 x 5, offset (1, 1), 36 tiles); window palette
  count 5/6 (0x20735C); when the frame set 0x4156 changed: palette set 0x4187 =
  set >> 4 (0x206FB6) and the frame glyphs (0x205504: frame set table 0x2056BA;
  tiles 6-8 frame pieces, 9 glyph 0x40, 4 arrow (base + 5), 5 cursor (set 0's
  base + 6), tile 0 cleared).
- Localisation layout (for the l10n worker): rows (0x4158), row width (0x415C),
  tiles per page (0x415D), position/size (0x4160/0x4162), text offset
  (0x415A/0x415B) are all variables, set only by 0x205596 and 0x2055E9 (and
  0x205F14/0x205F88, which move the text 4 cells right for a speaker box: no
  caller found by byte search, unreached; the portrait loader they call,
  0x206B2D, is a bare RET). Wider layouts mean other values there and tile
  ranges that fit (the text tiles start at tile 10; the name label at 0x40).
  Text comes by id through `text::string_address` (hook 1 in text.cpp).
- ROM quirks kept: the speaker scan 0x205FB3 skips the byte after a code 17 (the
  renderer does not; no text has `17` before its first glyph, likely); `say`
  merges mode bits 0-5 only; the first page's "open" sound depends on the mode
  being the default.

### The display queue (`src/game/display.*`)

- 0x20096A takes the queue (lock 0x510B bit 7; write pointer 0x5106; full when
  it is above 0x5060: then nothing is drawn). 0x2009DB (FILL) and 0x200A31
  (FILL_RUN) compute the map address 0x9000 + 64y + 2x (x modulo 32; plane 2 at
  +0x800 with flag 0x80), add the plane's scroll offset with flag 0x08
  (0x200984: shadow scroll 0x4FF4/0x4FF6, wrapping within the row and the 2 KiB
  map), and either append an 8-byte command {op, map high bits & 0x98, address,
  cols, rows, entry} and bump the count 0x5102, or with flag 0x04 draw at once
  (0x200FA1 / 0x200FDB). 0x200D03 (FRAME, op 6) and 0x200F0A (ERASE, op 0x0B)
  are still ROM calls. The consumer is 0x200F29 (opcode table 0x200F5E).
  Confirmed through the dialogue steps (every reveal and arrow cell goes through
  it); not registered as routines of their own yet (their 70+ callers' register
  use not checked).

### The task scheduler (`src/game/task.*`)

From 0x200158-0x200194 (walker), 0x202486/0x2024C4 (allocate), 0x20256B
(initialise and link), 0x2025BB (release), 0x202650 (set-up), 0x2027BD/0x2027C5
(head/tail steps). Confirmed by reading; walker and release confirmed by both
checks.

- Two kinds of task: fixed slots the main loop calls every tick (0x4100 dialogue,
  0x4180 the window palette fader 0x20714F-0x20716B (guess from its code), and
  0x4080, called from 0x208029 in some screens) and the task list: a doubly linked
  list sorted by priority (+8) from the head 0x4000 (always run, never checked)
  to the tail 0x4040 (priority 0xFF). Record: +0 resume address, +4 prev, +6 next,
  +8 priority, +9 kill, +0x0A pool, +0x0C parent (the creator's XIZ). Pools: 16 big
  records of 0x80 bytes at 0x4380 (ring 0x4F80), small records at 0x4B80 (16 x
  0x40 or 4 x 0x100 bytes; ring 0x4FA0), static records (pool 3, never given
  back); no free record -> dummy 0x4340, carry clear.
- The continuation mechanism: a step stores its successor with
  `lda XIX,<addr>; ld (XIZ),XIX` and returns; waits are steps that return until a
  condition holds; delays count a byte of the record down (the dialogue uses
  +0x0E). 3,546 such stores in the ROM (`docs/notes-disassembly.md`).
- Walker (0x200158): for each record after the head: tail -> stop; kill set ->
  release without running; pause (0x5AEC bit 15) -> skip; else call its step
  with XIZ = record; afterwards, kill set -> release. The registers are passed
  from step to step, so `task::run_list` threads them exactly (the steps run
  through `call_rom`), including WA = 0x5AEC and the flags of each compare.
- Readable model: `task::Slot`, `task::TaskRecord`, `run_list`, `free_record`.
  Registered: `task.run_list` (0x200158), `task.free_record` (0x2025BB), exact
  registers.

### Card list cells (`src/game/screens.*`, shims `routines_screens.cpp`)

- The deck-building list page 0x251E76 (reached from 0x2490F4 etc.) clears the
  cell tiles, then for each card of the tab in display order (index table at
  0x66EC; tab card counts at 0x253462 by tab +0x46; first card +0x44) that the
  player owns (0x64F6 + card, & 0x7F) draws a row of cells, 8 rows: name 0x2522AD
  (tiles 0x160 + 8 * row), count 0x2522C9 ("in deck/owned" from 0x510E + card and
  0x64F6 + card, 5 tiles at 0x1A0 + 5 * row), kind icon 0x252326 (glyph table
  0x253476 by ability kind, tile 0x1E0 + row), the row's card into the item list
  0x2533B3, the row count 0x2533CA/0x2533D4. The album list (0x25258B-0x252597)
  uses the name and kind cells too. Method: disassembly; confirmed by the checks.
- Number formatter 0x2182B1 (`screens::number_text`): 16-bit value, 5 digits
  with leading blanks (0x40, or 0x20 with the small digit glyphs 0x10-0x19 when
  B = 0), then the last `width` characters are moved to the front (LDIR), XHL =
  buffer + width. It tests only the low byte of each quotient (fine: the
  quotients are digits).
- Not rewritten: the page loop itself and its helpers (0x251E76-0x251F19:
  0x253445, 0x25347A, 0x252233, 0x253323, 0x2533FD, 0x252286, 0x200919), the
  sorting, paging, tab switching and the card detail screen. Bounded: the cells
  are the part the l10n layer needs (card names and numbers).

### Verification (2026-11-22)

Method: `tools/game/verify_all.sh` with `BUILD=work/build-game2
BUILD_RECOMP=work/build-game2-recomp` over all nine scripts (`cf2-fntest` all
routines, `--synthetic` on reload; `cf2-gamecheck --game all --poison`).
Numbers in the table below.

| Routine | Address | Captured entries | Failed | Synthetic | ROM states/entry | Charged/entry | Game-level calls |
|---|---|---|---|---|---|---|---|
| text.string_address | 0x2067FF | 4,104 | 0 | 6,250 (0 failed) | 30.0 | 29.0 | 26 |
| text.draw_glyph | 0x2459CC | 95,933 | 0 | 2,256 (0 failed) | 212.1 | 213.5 | 24,430 |
| text.next_arg | 0x206882 | 209,063 | 0 | - | 21.4 | 20.5 | 0 |
| text.draw_text | 0x205FE2 | 4,435 | 0 | 2,184 (0 failed) | 2517.2 | 2423.7 | 1,093 |
| text.draw_text_id | 0x205FDD | 825 | 0 | - | 5302.9 | 5227.5 | 755 |
| text.draw_plain | 0x206425 | 249 | 0 | 2,184 (0 failed) | 335.4 | 239.7 | 177 |
| text.draw_name | 0x206589 | 19,769 | 0 | 2,184 (0 failed) | 1145.1 | 1134.5 | 0 |
| text.draw_card_name | 0x206651 | 2,791 | 0 | 425 (0 failed) | 1855.9 | 1752.8 | 2,934 |
| text.draw_card_ability | 0x206686 | 28 | 0 | 425 (0 failed) | 1027.3 | 855.0 | 30 |
| text.draw_player_name | 0x2066B7 | 528 | 0 | - | 4829.4 | 4800.0 | 590 |
| text.draw_opponent_name | 0x2066E1 | 282 | 0 | - | 2732.0 | 2658.7 | 333 |
| card.record | 0x2518B1 | 317 | 0 | 425 (0 failed) | 29.0 | 30.0 | 211 |
| card.record_b | 0x24CD53 | 0 | 0 | 425 (0 failed) | - | - | 0 |
| card.record_or_first | 0x2183CD | 3,996 | 0 | 425 (0 failed) | 51.0 | 50.0 | 5,944 |
| card.rarity2 | 0x211D6F | 0 | 0 | 425 (0 failed) | - | - | 0 |
| card.rarity | 0x211D83 | 0 | 0 | 425 (0 failed) | - | - | 0 |
| dialogue.start | 0x205728 | 9 | 0 | - | 1071555.0 | 1071533.0 | 9 |
| dialogue.idle | 0x20573D | 207,749 | 0 | - | 67.3 | 63.2 | 197,370 |
| dialogue.wait_open | 0x2057C8 | 16 | 0 | - | 706.5 | 572.2 | 12 |
| dialogue.page | 0x205875 | 1,696 | 0 | - | 4286.8 | 4193.1 | 2,049 |
| dialogue.reveal_row0 | 0x20599F | 2,843 | 0 | - | 345.6 | 263.9 | 2,328 |
| dialogue.reveal_row1 | 0x2059E0 | 2,822 | 0 | - | 338.8 | 260.8 | 2,366 |
| dialogue.reveal_row2 | 0x205A2D | 1,521 | 0 | - | 308.3 | 251.2 | 1,225 |
| dialogue.wait_key_only | 0x205AD1 | 0 | 0 | - | - | - | 0 |
| dialogue.wait_key | 0x205ADC | 4,504 | 0 | - | 555.8 | 413.7 | 3,672 |
| dialogue.fast_delay | 0x205B04 | 0 | 0 | - | - | - | 0 |
| dialogue.next_page | 0x205B09 | 169 | 0 | - | 5180.4 | 3992.5 | 1 |
| dialogue.end_blink | 0x205BBA | 3,007 | 0 | - | 363.4 | 282.0 | 2,857 |
| dialogue.end_wait | 0x205BC9 | 0 | 0 | - | - | - | 0 |
| dialogue.close | 0x205BD9 | 499 | 0 | - | 67.0 | 25.0 | 545 |
| dialogue.close_erased | 0x205C13 | 0 | 0 | - | - | - | 0 |
| dialogue.wait_close | 0x205C34 | 0 | 0 | - | - | - | 0 |
| dialogue.prompt_input | 0x205C72 | 41,163 | 0 | - | 691.9 | 647.3 | 52,553 |
| dialogue.cancel_menu | 0x205DFD | 0 | 0 | - | - | - | 0 |
| dialogue.answer_delay | 0x205E1D | 703 | 0 | - | 21.9 | 25.6 | 288 |
| dialogue.after_answer | 0x205E38 | 18 | 0 | - | 103.2 | 48.3 | 0 |
| dialogue.say | 0x20680F | 1,719 | 0 | - | 98.9 | 69.9 | 3 |
| dialogue.say_mode | 0x206842 | 1,716 | 0 | - | 184.0 | 129.9 | 2,095 |
| dialogue.answered_yes | 0x2068A4 | 7 | 0 | - | 45.0 | 25.0 | 7 |
| dialogue.answered_no | 0x2068BA | 850 | 0 | - | 22.4 | 25.0 | 850 |
| dialogue.close_box | 0x20570A | 403 | 0 | - | 56.0 | 40.0 | 545 |
| dialogue.init | 0x205596 | 9 | 0 | - | 5306.0 | 5317.0 | 9 |
| dialogue.setup_window | 0x2055E9 | 919 | 0 | - | 498.8 | 535.7 | 987 |
| dialogue.frame_glyphs | 0x205504 | 379 | 0 | - | 878.0 | 570.0 | 350 |
| task.run_list | 0x200158 | 265,289 | 17 | - | 3778.9 | 3590.6 | 265,275 |
| task.free_record | 0x2025BB | 28,200 | 0 | - | 91.3 | 120.0 | 3,537 |
| list.number_text | 0x2182B1 | 285 | 0 | 272 (0 failed) | 500.1 | 560.0 | 189 |
| list.name_cell | 0x2522AD | 56 | 0 | 464 (0 failed) | 948.0 | 730.0 | 56 |
| list.in_deck_count | 0x252315 | 48 | 0 | 464 (0 failed) | 32.0 | 40.0 | 0 |
| list.count_cell | 0x2522C9 | 48 | 0 | 464 (0 failed) | 1946.0 | 1860.0 | 48 |
| list.kind_cell | 0x252326 | 56 | 0 | 464 (0 failed) | 319.6 | 107.5 | 56 |
| list.row_item | 0x2533B3 | 44 | 0 | 464 (0 failed) | 46.0 | 60.0 | 44 |
| list.rows_reset | 0x2533CA | 24 | 0 | 464 (0 failed) | 24.0 | 30.0 | 24 |
| list.rows_add | 0x2533D4 | 142 | 0 | 464 (0 failed) | 25.0 | 30.0 | 142 |

"Captured entries" sum the nine scripts (`cf2-fntest`, the same entries the
overrides run at); "Synthetic" are `--synthetic` cases on reload (new: numbers
0-65535 around every digit boundary x widths 0-7 x both digit sets; the list
cells for every card of every tab with varied owned/in-deck counts); "Game-level
calls" sum `cf2-gamecheck` B's override calls (lower than the captured entries
where readable code now calls the readable version directly, e.g. the dialogue
calls `string_address` and `next_page` in C++). Confidence: confirmed.

- `task.run_list` fails 17 of 265,289 captured entries (1-5 per script), all in
  bytes/registers that depend on HLE BIOS or flash state outside RAM (the
  cf2-fntest ROM-call limit above); the game-level check of the same routine is
  "same game" in all nine scripts. Every other routine: 0 failures.
- Game level (`--game all --poison`), all nine scripts: 0 differing ticks
  (story_duel 47,353, deck_save 51,027, reload 3,259, tutorial 8,923,
  capcom_duel 47,513, free_battle_win 39,915, glossary_options 10,286,
  world_map 15,788, story_duel2 41,211 ticks compared), save flash the same,
  busy VBlanks equal in A and B, single-tick tearing 12 ticks in total. The
  dead-store bytes 0x4080-0x4083 differ at 76/76/76/95 ticks in
  capcom_duel/deck_save/story_duel/tutorial and nowhere else.
- Never reached by the scripts (checked by reading only): dialogue steps
  wait_key_only (mode wait 0x80), fast_delay (B held on a page), end_wait,
  close_erased (erase close), wait_close (close animation), cancel_menu (menu c
  >= 0x10); the slow reveal (4 frames per tile: style 0's default mode 0x3F;
  every script runs style 1, 0x2F).
- `ctest`: 24/24 in work/build-game2 (new test `game`: `cf2-game-tests`, 55
  ROM-free checks of map addresses, the queue, number text, flag helpers, the
  dialogue queue and task record release).

### Mutation check (`tools/game/mutate.py`)

Replaces `work/game/mutate.py`: works on a scratch copy of the tree
(`work/game/mut/tree`, build `work/build-game-mut`), so it never edits files
another worker has open; `--head FILE` takes a file mid-edit from git HEAD;
each mutation names its script and routine groups; it runs the ROM-free unit
tests first, then `cf2-fntest`; file times are bumped so make always rebuilds.
36 mutations (9 text/card from the first set, 4 display queue, 16 dialogue,
3 task list, 4 card list): 34 caught (25 by cf2-fntest on a script, 9 by the
ROM-free unit tests), 2 missed, both unshowable with the ROM's data:
"scan code 17 quirk" (no main-table text has code 17 before its first glyph:
`work/game2/scan17.py` over all 6,250 ids) and "reveal speed" (the slow reveal
is never used, above). The earlier text set's two misses (empty card slot,
rarity above 4) are left out of the default list for the same reason.
Confidence: confirmed.

### ROM bugs and quirks found (kept)

- 0x20270D stores a leftover XDE as slot 0x4080's resume address (dead store;
  see "Registers leak").
- Code that reads leftover registers across ticks exists (XHL, found by
  poisoning); harmless in the ROM because the producers are deterministic.
- 0x205FB3 (speaker scan) skips the byte after code 17; the renderer does not.
  No text triggers it.
- 0x2068D0/0x2068DA (cursor set/get) and the speaker box code 0x205F14/0x205F88
  have no callers found; the portrait loader 0x206B2D is a bare RET.
- The walker runs the head record without checking it (by design: it is the
  list's fixed first step 0x2027BD).

### Edits to shared files

- `src/recomp/main.cpp` (`--hooks`, listed above), `src/recomp/recomp.cmake`
  (`--hooks src/game/hooks.txt`, `target_sources(cf2_game ...)` for the new
  files, `cf2-game-tests` + `add_test(game)`).
- `src/game/text.cpp`, `text_render.*`: not edited (the l10n worker's hooks
  there are used as they are; the dialogue calls `text::draw_text`,
  `draw_name`, `string_address`).

### Open issues and next systems

1. Make the dialogue steps leave the ROM's registers (then drop their
   `dead_store` masks and the 0x4080 exception); find the XHL reader.
2. Register the display queue routines 0x2009DB/0x200A31 (+0x200D03, 0x200F0A)
   themselves after checking their callers' register use; rewrite the VBlank
   consumer 0x200F29.
3. Card list: the page loop 0x251E76 and its helpers, sorting (0x66EC order),
   paging/tabs, the album page 0x252573-0x2525B8, the card data screen
   (0x24256B in the duel, 0x24DE7D/0x24E233), the duel hand list (0x2195C9).
4. cf2-fntest: run ROM calls on a machine whose non-RAM state matches (needs a
   machine state copy), so routines that call BIOS-using code check cleanly.
5. Task allocation 0x202486/0x2024C4/0x202598 and the 0x4180 fader task.
6. Scripts that reach the unreached dialogue paths (B held on a page, menus with
   c >= 0x10, the close animation).

## 2026-11-22 (wave 5: screens worker)

Goal of this wave: readable code for the screens whose layout limits block
translation, with positions and widths from a layout table a language pack can
change. Build dirs `work/build-screens` (ROM-less: cf2-fntest, cf2-game-tests)
and `work/build-screens-recomp` (CF2_ROM: cf2-gamecheck). Logs under
`work/screens/`.

### The register gap is closed (dialogue and window steps leave the ROM's registers)

- **The XHL reader.** `CF2_POISON_REGS=xhl` changed `tutorial` from tick 3,686
  (RAM 0x4B84-0x4B87). The trace of that tick (`work/game2/trace_tut.txt`, an
  `ngpc-run --trace` of tutorial frames 3,670-3,690) shows the reader: the duel
  task step 0x23B4A0 (task record 0x4A80, the tutorial's demo duel) calls
  0x23B098, which loads BC, QBC and HL from a field slot record (XIX+0x0E,
  +0x00, +0x02) and jumps to 0x239F59; there 0x239FC6 `cp L,QL` compares L with
  QL, which nothing on that path loaded, and 0x239FC9-0x239FD9 store the result
  into 0x4B84-0x4B87. So QL (bits 16-23 of XHL) is a leftover from whatever code
  last set XHL in register bank 0, a tick or more earlier. Method: trace (lines
  288,233-288,531 of that file). Confidence: confirmed. A ROM bug (0x23B098
  passes an unset QL to a routine whose other callers set it), harmless in the
  ROM because the leftover is deterministic.
- Why the earlier scan (`work/game2/stale.py`) missed it: it ignored register
  banks, and the VBlank handler (bank 1, SR 0xB9xx) writes XHL at 0x200871, so
  the scan took bank 0's XHL as overwritten. The note "XHL is overwritten every
  tick by 0x200876" (above) is wrong for the same reason: that write is bank 1's
  XHL. Confidence: confirmed (trace: SR of those lines).
- So leftovers are live: XDE flows into 0x20270D (`ld (0x4080),XDE`), QL into
  0x239FC6. Proving every leftover dead is not possible; the steps now leave the
  ROM's registers instead. `src/game/dialogue.cpp` was rewritten so that every
  step and the window set-up thread the live CPU registers: each register write
  the ROM does is made at the same point (register parts named `wa/a/w`, `bc`,
  `de`, `h/l`), and the routines the ROM calls run through `call_routine` with
  the registers the ROM sets up (renderer 0x205FE2, name drawer 0x206589, glyph
  0x2459CC, string lookup, next argument, the display fills) or through
  `rom::Calls`, which now works on the live registers (`src/game/rom.h`) instead
  of a copy of the entry registers. Internal helpers model their register
  effects: 0x2067D5 (tile fill: H = 0, the rest kept), 0x205FB3 (speaker scan:
  XDE past the codes, C = the last byte), 0x206ABC (backdrop: BC = right/bottom,
  QWA = BC when stored), 0x205696 (frame glyph: XBC = 0x0020:glyph, A = 2 * set),
  0x206512 (speaker label: XHL and XDE saved). Only F is left different.
- New registered routines: `display.fill` 0x2009DB and `display.fill_run`
  0x200A31 with every register as the ROM leaves it (queued: WA = scrolled map
  address, XIX = queue pointer after the command, L = high & 0x98, carry set;
  full: WA = unscrolled address, XIX = pointer, carry clear; drawn at once: XWA =
  the row after the last, XIX = entry after the last cell, D/E = first/after-last
  offsets, H = cols, BC = 0, carry clear). Method: disassembly 0x20096A-0x200A79,
  0x200FA1-0x201008. Confidence: confirmed by cf2-fntest (below).
- Table: the dialogue steps and window set-up now declare only F as unused; the
  `dead_store` field of `Routine` is gone, `override.cpp` poisons `unused` only,
  and `cf2-gamecheck` no longer excludes 0x4080-0x4083 (the "dead-store bytes"
  line is gone).
- Checks (2026-11-22, first runs): `cf2-fntest --routines dialogue,window,display`
  on reload and tutorial, all routines on story_duel and deck_save: every
  dialogue/window/display entry matches with all registers but F compared
  (story_duel: idle 38,909, page 241, reveal rows 730/767/449, wait_key 1,024,
  prompt_input 4,494, fill 11,309, fill_run 2,939 entries ...); only the known
  `task.run_list` BIOS/flash entries differ (3 and 5). `cf2-gamecheck --game all
  --poison` with no exclusion: tutorial 8,923 ticks, reload 3,259,
  glossary_options 10,286: same game (tutorial is the script whose game changed
  with XHL poisoned). The full table over all scripts is below (Verification).

- Display fill cost: with 0x2009DB/0x200A31 installed as overrides, B got one
  more busy VBlank than A in 4 scripts (tick 4,810 of story_duel, a 34x34 fill
  drawn at once) and that one tick differed (scroll plane 2 y, K2GE 0x8035, and
  RAM 0x6FD8-0x6FD9 change by frame, not by tick). The charge was refitted from
  `cf2-fntest --cost-report` (new option: the entries whose charge is furthest
  from the ROM's states): a queued command 152 states, scrolled +81, drawn at
  once +18 per cell and +18 per row (exact to a state for 22x15, 32x32 and 34x34
  fills). Confidence: confirmed (the busy VBlanks are equal after it, below).
- `cf2-gamecheck` counted ticks in 16 bits, so on bot_shop (100,000 frames) B
  stopped at tick 65,534 and on bot_story nothing past it was compared. Ticks are
  now counted without wrapping (`TickClock`), and when the busy VBlank counts of A
  and B differ it lists the first 40 of each (frame:tick). Confidence: confirmed
  (bot_story: 300,053 ticks compared).
- Result after both, `tools/game/verify_all.sh gamecheck` (now also runs the
  bot_*.txt scripts), all routines, poisoned, no exclusion
  (`work/screens/v2/`): every script the same game, busy VBlanks equal in A and
  B: story_duel 47,353 ticks, deck_save 51,027, reload 3,259, tutorial 8,923,
  capcom_duel 47,513, free_battle_win 39,915, glossary_options 10,286,
  world_map 15,788, story_duel2 41,211, bot_shop 100,053, bot_story 300,053.
  Confidence: confirmed.

### The layout table (`src/game/layout.*`)

What it is: a list of named integer fields, each with the ROM's value and the
range the readable code that uses it handles. The readable code asks
`layout::get(id)`; with no table active (the default) every field is the ROM's
value, so Japanese play is unchanged (the checks above run that way). A pack
lists only the fields it changes. `Table::load(json)` takes the pack's
`"layout"` object, checks every member (known key, integer, in range) and then
the fields together (`Table::check`: yes left of no; the card name and count
cells on plane 2 must not overlap; the name must stay on the 20-column
screen); any error leaves the table unchanged. `layout::load_file(path)` reads
the `"layout"` object of a language file (or a bare object) for tools; the
environment variable `CF2_LAYOUT=FILE` (read in `use_game_code_from_env`, so
`cf2` with `CF2_GAME=all`) and `cf2-gamecheck --layout FILE` (machine B only)
use it. ROM-free unit tests: `cf2-game-tests` `test_layout`, `test_panel`.

Fields (ROM value, range):

| Key | ROM | Range | Used by | ROM source |
|---|---|---|---|---|
| `prompt.yes_no.yes_x` | 5 | 1-17 | dialogue cursor (0x205D1A/0x205E94) for records 0x2061B2/0x2061BE item 0 | record bytes |
| `prompt.yes_no.no_x` | 10 | 1-17 | the same, item 1 (0x2061B8/0x2061C4) | record bytes |
| `prompt.yes_no_alt.yes_x` | 2 | 1-17 | second layout (0x412A != 0): 0x2061CA/0x2061D6 | record bytes |
| `prompt.yes_no_alt.no_x` | 7 | 1-17 | 0x2061D0/0x2061DC | record bytes |
| `prompt.choice.x` | 2 | 1-17 | 2/3-choice records 0x206356-0x20637A | record bytes |
| `card_list.top` | 3 | 3 (fixed) | list.page map records | 0x251F1A-0x251F43 |
| `card_list.kind.x` | 2 | 0-19 | list.page, kind icon column (plane 1) | 0x251F1A |
| `card_list.name.x` | 3 | 0-19 | list.page, name column (plane 2) | 0x251F28 |
| `card_list.name.tiles` | 8 | 1-8 | list.page: name capacity, tile stride (0x160 + n * row), map width | 0x251F28, 0x2522B4 |
| `card_list.count.x` | 13 | 0-15 | list.page, "in deck/owned" column (5 tiles, plane 2) | 0x251F36 |

Why these limits (confirmed by reading the code; "fixed" ones are not done):
the cursor is drawn one column left of an item's x (`x - 1`, 0x205D45), so x
>= 1; a yes/no prompt's cursor moves left/right between its two items, so yes
< no. The card names get 8 tiles per row at 0x160 + 8 * row and the count cells
start at 0x1A0, so more than 8 name tiles needs the count tiles moved (and the
album page 0x252548, which shares the name cells and has its own map records,
rewritten): not done, so the range stops at 8. The list's rows cannot move
(`card_list.top` fixed) because the cursor bar and the "OPTIONで ならびかえ"
label under the list are drawn by ROM code at fixed rows: seen when trying
top = 4 (`work/screens/png/lay/deck-make_B.png`, the 8th row lands on the
label's row). Confidence: confirmed (frames viewed).

Trying a layout: `cf2-gamecheck --input tests/inputs/deck_save.txt --game all
--layout work/screens/layout_test.json --png DIR` (name x 4, 7 name tiles,
count x 12, kind x 3, yes x 4, no x 11). Viewed: `deck-make_B.png` shows the
rows with the kind icons, names and counts in the new columns and the names
cut to 7 tiles; the yes/no cursor moves one column (the display queue bytes
differ from tick 792, the name entry's confirmation). The game goes on the same
way: all 51,027 ticks are compared (B never loses its place), the busy VBlanks
are equal, the save flash is the same at the end; the reported differences
(first 3 shown) are display queue bytes 0x500C-0x5024 and map VRAM. Whether
every one of the 4,434 differing ticks is only queue/VRAM was not listed
(likely). Confidence: confirmed for what is listed.

**For the text worker (not edited by me; please wire these in your files):**

1. Pack format: read an optional `"layout"` object from the language file and
   pass it to `layout::Table::load()` (a `Table` owned by the loaded
   `Language` is simplest), then `layout::set_active(&table)` when the language
   becomes active (and `set_active(nullptr)` when none is). `check.py` could
   check the same keys and ranges (`layout::fields()` lists key, ROM value,
   min, max and a description; a `--list-layout` dump could feed it).
   Suggested docs/l10n.md section "Layout": the table above.
2. The yes/no label (text_render.cpp `yes_no()`) is drawn from the ROM label
   (5 blanks, はい, 3 blanks, いいえ: "はい" at column 5, "いいえ" at column 10,
   13 tiles) or its translation. With a layout, the translated label should be
   placed at `layout::get(YES_X)` / `NO_X` (ALT_* for the second layout), which
   is where the cursor now goes. Correction to docs/l10n.md ("Room"): the second
   cursor is at column 9, in front of the label at column 10, not at 12
   (records 0x2061B8 x = 10, 0x2061C4 x = 10).
3. The choice lists (`choices()`) draw their labels from tile 12 (column 2) and
   give each label `width - 2` tiles; with `prompt.choice.x` the labels should
   start at that column (tile 10 + x) with `width - x` tiles.

### Card list pages (`src/game/screens.cpp`: `list_page`, `album_page`)

- **0x251E76 deck building list page** (`list.page`): calls the screen's ROM
  set-up helpers (0x253445, 0x25347A, 0x252233, 0x253323, 0x2533FD; not
  rewritten), blanks the cell tiles (names 0x160.., 8 x name tiles; counts
  0x1A0.., 40; kind icons 0x1E0.., 8, transparent glyph 0x20), resets the row
  count, clears the row cards (0x253399), skips to the page's first owned card
  (0x252286: WA = index in display order, page = XIZ+0x47), then walks the
  display order table 0x66EC from there: each card the player owns (0x64F6 +
  card != 0) gets a row (name cell, count cell 0x2522C9, kind cell 0x252326, row
  card 0x2533B3, row count 0x2533D4) until 8 rows or the end of the tab (tab
  sizes 0x253462). Then three display command records (0x200919, opcode 8 =
  0x200DCD "panel": tiles `entry..` on the map at a cell, `cols` per row, rows =
  tiles / cols; with a text pointer whose top byte is 0x40 it draws no text)
  put the cells on the map: names (plane 2, 0x90C6 = cell (3, 3), 8 x 8 tiles
  from entry 0x0360), counts (plane 2, (13, 3), 5 x 8 from 0x03A0), kinds
  (plane 1, (2, 3), 1 x 8 from 0x21E0); last 0x2533DD keeps the cursor row in
  range. Method: disassembly 0x251E76-0x251F43, 0x200919-0x200935,
  0x200DCD-0x200E62, 0x252286-0x2522AC, 0x2533DD-0x2533F4. Confidence:
  confirmed (cf2-fntest, every register).
- **0x25253F card album page** (`list.album_page`): the same frame, but every
  card index of the tab is a row (8 per page from page * 8, 0x252647); the card
  number cell (0x2526A1: tab letter glyph + number, 4 tiles at 0x140 + 4 * row)
  on every row; name, copies owned (0x252672: 2 tiles at 0x1A0 + 2 * row) and
  kind only for a card the player has seen (0x550E + card, bit 7; 0x252650).
  Records 0x2525FC names (8, 3), 0x2525E0 numbers (2, 3), 0x25260A counts
  (17, 3), 0x2525EE kinds (7, 3, plane 1). Method: disassembly
  0x25253F-0x2526F2. Confidence: confirmed (cf2-fntest).
- In both, the readable code builds the map commands from the layout table
  instead of the ROM records (the queued bytes are the same with the ROM's
  layout; XIY is left past the ROM record each call read, as 0x200919 leaves
  it, though 0x2533DD overwrites it right after), and draws the names through
  its own name cell (0x2522AD's code with the name tile count from the table:
  tiles 0x160 + n * row, capacity n), so 0x2522AD itself stays the ROM's (other
  callers keep 8 tiles). Card names go through `text::draw_card_name` ->
  `draw_name` and the l10n remap, so a pack's names are drawn into the layout's
  tiles.
- Costs: fit to `cf2-fntest --cost-report` per page (tile copy 118 per tile on
  the list page, 84 on the album page, 40 per card index looked at; they also
  absorb the cells' estimate errors): list.page 42,277 vs ROM 42,289 states per
  entry, album 27,565 vs 27,523.
- Card record lookup (`cards::record_address`) now forms 4 * card in 16 bits and
  adds it as a signed offset, as the ROM (`ld XHL,(XHL+WA)`): bot_story calls
  0x2183CD with card 0x6565 from 0x21AE08 (frame 280,672), where the old 32-bit
  sum read another word (cf2-fntest failure, now gone). Confidence: confirmed.

### Verification (wave 5, 2026-11-22)

Method: `tools/game/verify_all.sh both` with `BUILD=work/build-screens
BUILD_RECOMP=work/build-screens-recomp OUT=work/screens/v4` over all eleven
scripts (the nine .steps scripts plus bot_shop and bot_story); the table is
`tools/game/fn_table.py work/screens/v4` (new: sums the logs). Captured entries
and game-level calls sum all eleven scripts. Confidence: confirmed.

| Routine | Address | Captured entries | Failed | Synthetic | ROM states/entry | Charged/entry | Game-level calls |
|---|---|---|---|---|---|---|---|
| text.string_address | 0x2067FF | 11,789 | 0 | 6,250 (0 failed) | 30.0 | 29.0 | 34 |
| text.draw_glyph | 0x2459CC | 287,749 | 0 | 2,256 (0 failed) | 201.2 | 202.2 | 45,096 |
| text.next_arg | 0x206882 | 572,728 | 0 | - | 21.5 | 20.6 | 0 |
| text.draw_text | 0x205FE2 | 11,113 | 0 | 2,184 (0 failed) | 2149.6 | 2041.9 | 1,358 |
| text.draw_text_id | 0x205FDD | 1,353 | 0 | - | 4183.1 | 4095.5 | 2,771 |
| text.draw_plain | 0x206425 | 341 | 0 | 2,184 (0 failed) | 363.4 | 267.0 | 177 |
| text.draw_name | 0x206589 | 85,731 | 0 | 2,184 (0 failed) | 894.1 | 872.8 | 0 |
| text.draw_card_name | 0x206651 | 11,677 | 0 | 425 (0 failed) | 1343.5 | 1216.8 | 5,427 |
| text.draw_card_ability | 0x206686 | 102 | 0 | 425 (0 failed) | 997.7 | 827.4 | 30 |
| text.draw_player_name | 0x2066B7 | 1,727 | 0 | - | 4829.4 | 4800.0 | 840 |
| text.draw_opponent_name | 0x2066E1 | 1,337 | 0 | - | 2706.3 | 2632.3 | 482 |
| card.record | 0x2518B1 | 1,213 | 0 | 425 (0 failed) | 29.0 | 30.0 | 250 |
| card.record_b | 0x24CD53 | 2 | 0 | 425 (0 failed) | 29.0 | 30.0 | 0 |
| card.record_or_first | 0x2183CD | 41,516 | 0 | 425 (0 failed) | 51.0 | 50.0 | 7,660 |
| card.rarity2 | 0x211D6F | 0 | 0 | 425 (0 failed) | - | - | 0 |
| card.rarity | 0x211D83 | 0 | 0 | 425 (0 failed) | - | - | 0 |
| dialogue.start | 0x205728 | 11 | 0 | - | 1071555.0 | 1071533.0 | 11 |
| dialogue.idle | 0x20573D | 568,033 | 0 | - | 71.5 | 67.3 | 568,772 |
| dialogue.wait_open | 0x2057C8 | 16 | 0 | - | 706.5 | 572.2 | 12 |
| dialogue.page | 0x205875 | 5,382 | 0 | - | 4034.0 | 4207.8 | 5,596 |
| dialogue.reveal_row0 | 0x20599F | 9,080 | 0 | - | 344.9 | 386.7 | 3,390 |
| dialogue.reveal_row1 | 0x2059E0 | 8,001 | 0 | - | 336.5 | 376.5 | 3,410 |
| dialogue.reveal_row2 | 0x205A2D | 3,689 | 0 | - | 297.8 | 335.3 | 1,817 |
| dialogue.wait_key_only | 0x205AD1 | 0 | 0 | - | - | - | 0 |
| dialogue.wait_key | 0x205ADC | 11,062 | 0 | - | 596.4 | 566.5 | 4,994 |
| dialogue.fast_delay | 0x205B04 | 0 | 0 | - | - | - | 0 |
| dialogue.next_page | 0x205B09 | 553 | 0 | - | 5167.1 | 4279.0 | 1 |
| dialogue.end_blink | 0x205BBA | 7,298 | 0 | - | 369.8 | 398.3 | 3,663 |
| dialogue.end_wait | 0x205BC9 | 0 | 0 | - | - | - | 0 |
| dialogue.close | 0x205BD9 | 1,571 | 0 | - | 67.0 | 25.0 | 749 |
| dialogue.close_erased | 0x205C13 | 0 | 0 | - | - | - | 0 |
| dialogue.wait_close | 0x205C34 | 0 | 0 | - | - | - | 0 |
| dialogue.prompt_input | 0x205C72 | 52,025 | 0 | - | 734.8 | 857.3 | 72,618 |
| dialogue.cancel_menu | 0x205DFD | 0 | 0 | - | - | - | 0 |
| dialogue.answer_delay | 0x205E1D | 3,171 | 0 | - | 23.3 | 26.7 | 348 |
| dialogue.after_answer | 0x205E38 | 122 | 0 | - | 104.2 | 68.1 | 0 |
| dialogue.say | 0x20680F | 5,910 | 0 | - | 98.9 | 69.9 | 3 |
| dialogue.say_mode | 0x206842 | 5,903 | 0 | - | 184.0 | 129.8 | 5,615 |
| dialogue.answered_yes | 0x2068A4 | 13 | 0 | - | 45.0 | 25.0 | 11 |
| dialogue.answered_no | 0x2068BA | 850 | 0 | - | 22.4 | 25.0 | 850 |
| dialogue.close_box | 0x20570A | 1,207 | 0 | - | 56.0 | 40.0 | 749 |
| dialogue.init | 0x205596 | 11 | 0 | - | 5306.0 | 5317.0 | 11 |
| dialogue.setup_window | 0x2055E9 | 3,271 | 0 | - | 508.9 | 545.5 | 1,381 |
| dialogue.frame_glyphs | 0x205504 | 883 | 0 | - | 878.0 | 570.0 | 507 |
| display.fill | 0x2009DB | 177,061 | 0 | - | 541.5 | 539.3 | 27,754 |
| display.fill_run | 0x200A31 | 56,779 | 0 | - | 194.0 | 192.5 | 11,908 |
| task.run_list | 0x200158 | 665,322 | 21 | - | 3791.8 | 3614.4 | 665,381 |
| task.free_record | 0x2025BB | 64,022 | 0 | - | 91.3 | 120.0 | 5,260 |
| list.number_text | 0x2182B1 | 378 | 0 | 272 (0 failed) | 499.6 | 560.0 | 189 |
| list.name_cell | 0x2522AD | 82 | 0 | 464 (0 failed) | 854.8 | 641.2 | 4 |
| list.in_deck_count | 0x252315 | 48 | 0 | 464 (0 failed) | 32.0 | 40.0 | 0 |
| list.count_cell | 0x2522C9 | 48 | 0 | 464 (0 failed) | 1946.0 | 1860.0 | 4 |
| list.kind_cell | 0x252326 | 82 | 0 | 464 (0 failed) | 328.7 | 117.1 | 4 |
| list.row_item | 0x2533B3 | 52 | 0 | 464 (0 failed) | 46.0 | 60.0 | 0 |
| list.rows_reset | 0x2533CA | 31 | 0 | 464 (0 failed) | 24.0 | 30.0 | 6 |
| list.rows_add | 0x2533D4 | 165 | 0 | 464 (0 failed) | 25.0 | 30.0 | 18 |
| list.page | 0x251E76 | 8 | 0 | - | 42289.1 | 42276.9 | 8 |
| list.album_page | 0x25253F | 10 | 0 | - | 27522.9 | 27564.8 | 10 |

- `task.run_list` fails 21 of 665,322 captured entries (1-5 per script), all
  the known BIOS/flash-state limit of cf2-fntest's ROM calls (bytes 0x6C28,
  0x6E94, 0x4288, 0x64C3, 0x6557-0x6565, flash addresses); every other routine
  0 failures, now with every register but F compared for the dialogue steps,
  window set-up, display fills and list pages.
- Game level (`--game all --poison`, no RAM exclusion left besides the stack and
  DAC timing bytes): every script the same game, save flash the same, busy
  VBlanks equal: story_duel 47,353 ticks, deck_save 51,027, reload 3,259,
  tutorial 8,923, capcom_duel 47,513, free_battle_win 39,915, glossary_options
  10,286, world_map 15,788, story_duel2 41,211, bot_shop 100,053, bot_story
  300,053; single-tick tearing 14 ticks in total.
- `cf2-verify` (no overrides), story_duel, 47,400 frames: LOCKSTEP OK.
  `ctest`: 34/34 in work/build-screens and in work/build-screens-recomp.
  `cf2-game-tests`: 94 checks (new: `test_layout`, `test_panel`).
- Never reached by any script (read only): dialogue wait_key_only, fast_delay,
  end_wait, close_erased, wait_close, cancel_menu (as before); the backdrop
  store 0x206AC3 (0x5AEF is never set: no `I 206AC3` in any coverage file of
  work/game/cov/); card.rarity/rarity2.

### Mutation check (wave 5)

`MUT_TREE=work/screens/mut/tree MUT_BUILD=work/build-screens/mut
tools/game/mutate.py` (new: `MUT_TREE`/`MUT_BUILD` pick the scratch tree and
build). The dialogue mutations were rewritten for the register-exact code, and
new ones target the registers the steps leave, the display fill registers and
the list page. 54 mutations: 50 caught (12 by the ROM-free unit tests, 38 by
cf2-fntest), 4 missed, none showable with the game's data:

| Missed | Why |
|---|---|
| reveal speed (4 -> 3 frames per tile) | the slow reveal is never used (every script runs style 1, mode 0x2F) |
| scan code 17 quirk | no main-table text has code 17 before its first glyph (`work/game2/scan17.py`) |
| backdrop: C (right column) | the backdrop rectangle is only stored when 0x5AEF != 0, never in any script |
| page: XIY past the record | equivalent: 0x2533DD loads XIY right after the last record |

Register-only mutations caught: the tile fill's H = 0, `done`'s W, the
after-page A, the continuation address in XIX, frame glyphs' XIX, the fill's L,
H (drawn at once), E (drawn at once) and carry. Confidence: confirmed.

### ROM bugs and quirks found (wave 5)

- 0x23B098 (duel field-slot task 0x23B4A0) jumps to 0x239F59 with QL not set;
  0x239FC6 `cp L,QL` reads a leftover XHL (above). Kept (the readable code
  leaves XHL as the ROM).
- 0x21AE08 passes card number 0x6565 to 0x2183CD in bot_story (frame 280,672):
  a garbage card number; the 16-bit signed index reads a word below the card
  table. Kept.
- The display command records hold map addresses with the plane bit applied by
  the handler (0x200DF5), not in the address.

### Edits to shared files (wave 5)

- `src/recomp/recomp.cmake`: `src/game/layout.cpp` added to `cf2_game`.
- No edit to `CMakeLists.txt` or `src/recomp/main.cpp`; no file of the text,
  gfx or bot workers edited.

### Open issues and next systems

1. Text worker: read the pack's `"layout"` object and draw the yes/no label and
   choice labels at the layout's columns (requests above).
2. Wider card names (more than 8 tiles): move the count cells' tiles after the
   names (readable count cells taking a tile base), then lift the 8-tile limit
   of `card_list.name.tiles` / `card_album.name.tiles`.
3. The list's cursor bar and the label row under it (ROM code with fixed rows),
   so `card_list.top` can move; sorting, paging and the SNK/CAP/AC/RE tab row
   (0x2533FD, 0x253445, 0x25347A, 0x252233, 0x253323 are still ROM).
4. The card detail screen (0x24DE7D/0x24E233: labels "キャラクターテキスト" 10
   tiles, "能力なし" 8, "◼援護してくれるキャラ" 11, the card text area 3 x 18),
   the duel hand list (0x2195C9, names in 8 tiles at 0x60 + 8 * row) and the
   deck building button bar (text 51 "けってい　　やめる　　　くずす", 16 tiles with
   the cursor columns fixed in code at 0x24935C): fixed areas that need layout
   fields the same way.
5. The display command list runner 0x200919 and its other opcodes (text
   panels, opcode 8 with text, used by 0x200E59 for 33 draws) as readable code:
   then every panel's position and tiles can come from the layout table.

### Later bot scripts (wave 5, after the table above)

The bot worker added `bot_rooftop` (fresh cart, 135,600 frames, reaches deck
make) and `bot_grind` (starts from the save `bot_rooftop` writes, named by its
`# save:` header; 569,000 frames, deck make, many free battles).
`tools/game/verify_all.sh` now starts a bot script from the save its `# save:`
header names (as `run_cov.sh` does). Run 2026-11-22 (`work/screens/v5/`), all
routines: cf2-fntest every routine 0 failures but `task.run_list` (3 and 7, the
known BIOS/flash entries); list.page 14 + 136 more entries, all matching.
cf2-gamecheck `--game all --poison`: bot_rooftop 135,653 ticks and bot_grind
569,054 ticks, the same game, busy VBlanks equal (5/5, 4/4), save flash the
same. Confidence: confirmed.

## 2026-11-22 (wave 6: cards worker)

Goal: every card screen draws its card text through the text path with
positions and tile counts from the layout table, so a pack's card names,
ability names, card texts and profiles get the room the screen has. Build dirs
`work/build-cards` (ROM-less) and `work/build-cards-recomp` (CF2_ROM). Both were
configured on a snapshot (`work/cards/tree`: git HEAD plus only this worker's
files and its edits to the shared files), because other workers' files were
mid-edit in the shared tree (a link error in `text_render.cpp` -> `names::`).
Logs and frames under `work/cards/`, screenshots under
`work/l10n/shots/wave6/cards/`.

### Which tiles the card screens leave free (method for the wider cells)

- Method: `cf2-gfx-shot --dump-at` every 10 frames of `deck_save` frames
  47,950-50,050 (deck building, the count mode, the tab row, the button bar,
  the album, the card viewer), then `tools/game/tiles_used.py` (new: the union
  of the tile numbers both scroll-plane maps and the shown sprites reference).
- Deck building list (frames 48,290-48,870, 59 dumps): tiles 0x114-0x15F and
  0x1C8-0x1DF are never referenced; the button bar (けってい/やめる/くずす,
  frames 48,880-48,990) uses 0x114-0x133. So 0x134-0x15F and 0x1C8-0x1DF are
  free on the list. Confidence: confirmed for this script (likely in general:
  the other deck-make states the scripts reach use the same set).
- Card album list (frames 49,350-49,830, 49 dumps): 0x114-0x13F and
  0x1B0-0x1DF are never referenced. Confidence: confirmed for this script.
- Card viewer (frames 49,270-49,340): the ability row uses 0xA0-0xA8 (plane 2)
  and 0xAC (plane 1); 0xA9-0xAB are unused, 0xB0-0xBA belong to the support
  panel. Confidence: confirmed for this script.
- Design that follows: with more than 8 name tiles per row, the deck list's
  count cells move to 0x134 (40 tiles) and the album's to 0x120 (16 tiles);
  the names then take 0x160 + n * row, n at most 16 (0x160-0x1DF). With 8 or
  fewer the ROM's tiles are used, so the ROM layout is byte-exact. The card
  viewer's ability name gets at most 11 tiles (0xA1-0xAB).

### Routines rewritten (all register-exact with the ROM's layout)

| Routine | Address | What it does (from the disassembly) |
|---|---|---|
| list.count_cell | 0x2522C9 | (moved into `screens.cpp` as `count_cell(base)`) "in deck/owned" cell at `base` + 5 * row; the table entry keeps base 0x1A0 for the ROM's other callers (0x2532F7) |
| list.album_count_cell | 0x252672 | new: album copies owned (0x550E + card & 0x7F, via 0x252661) at `base` + 2 * row |
| list.count_step | 0x251F44 | new: one tick of the deck list's count mode (task step 0x2491AD): B (0x2008FB) redraws the row, A (0x200900) sets the count kept at +0x51, LEFT/RIGHT (0x2008C5, C = +-1) changes the copies in the deck (0x510E + card) when the deck has room (0x25250F: A = 0), the result is 0-3 and at most the copies owned; sound 0x4005, the deck total 0x252368 and record 0x249CE3. The cursor's row blinks: drawn (count 0x2522C9, name 0x2522AD, kind 0x252326) while +0x0F = 0, blank (0x25200A/0x25201C/0x25202E) while 1; +0x0E counts to 0x10 and flips +0x0F. The row's cells use the layout's tiles (that is why it had to be rewritten: it drew the ROM's 8-tile names over the moved counts, seen in `stresswide` frame 3,770 before the rewrite) |
| list.sort | 0x25347A | returns unless +0x4B bit 7 is set; clears 0x66EC (200 bytes), keeps the mode (+0x4B & 0x0F, above 4 -> 0), calls the mode from the table 0x2537ED, then runs the ROM code from 0x2534AF (sort label and mode icon: 0x2048F8, 0x2033D2, 0x206B30, 0x200AFB, 0x2009DB) in its own frame |
| list.by_number | 0x25353A | mode 0: positions 0..n-1 |
| list.seen_then_unseen | 0x253558 | seen cards (0x550E + card bit 7) in number order, then the unseen |
| list.by_bp | 0x25359E | mode 1: AC/RE tabs -> 0x253558; else seen cards by record +0x28 from 15 down to 1, then the unseen |
| list.by_sp | 0x253619 | mode 2: +0x29 from 6 (SNK, Capcom) / 15 (AC) / 10 (RE) down to 0 |
| list.by_kind | 0x253698 | mode 3: +0x23 from 3 down to 0 |
| list.by_rarity | 0x25377E | mode 4: +0x20 from 4 down to 0 |
| list.pages | 0x252233 | deck list: owned cards of the tab (0x64F6 + card != 0) -> +0x48 = pages - 1 (`div WA,E`), then 0x252273 clamps +0x47 |
| list.album_pages | 0x252626 | album: the tab size -> +0x48, then 0x252273 |
| list.tab_first | 0x253445 | +0x44 = the tab's first card (table 0x25345A: 1, 161, 321, 385) |
| list.page_number | 0x2533FD | page + 1 in small digits in tiles 0x1E8.., record 0x253437 at (18, 2) |
| cards.hand_list | 0x2195C9 | duel hand list: 5 names from index +0 - +2 of the list record XIX (+1 = count, +4 = card list), 8 tiles each at 0x60 + 8 * row (table 0x21962D), colours 0/3, record 0x21961F at (3, 3) plane 1 |
| cards.view_ability | 0x24DE7D | card viewer page 1 (see the next section) |
| cards.view_profile | 0x24DFEB | card viewer page 2: heading text 0x49 (0x4A for AC/RE) in 10 tiles at 0xA0 (record 0x24E6A6), the profile (text id at +0x26 of the record XIZ+0x70 points to) in the text area |

- Card viewer page 1 (0x24DE7D-0x24DFBF): an AC/RE card (card >= 0x141)
  blanks the kind tile 0xAC and draws text 0x46 (ACTION) or 0x47 (REACTION,
  card >= 0x181) into 10 tiles at 0xA0 (record 0x24E698, (1, 13)); a
  character card copies the u16 at the pointer 0x27F010 to 0x647A, draws the
  kind icon (glyph table 0x253476 by record +0x23 & 3) into 0xAC (record
  0x24E67C, (1, 13) plane 1), then the ability name (0x206686, 8 tiles at
  0xA1) or text 0x48 (能力なし) when the kind is 0 (record 0x24E68A, (2, 13)).
  The text (record +0x24, none when 0) is drawn by building a command record
  at 0x64D6 (the first 8 bytes of 0x24E6B4: (1, 15), 18 columns, 54 tiles from
  0x60; then 0x80000000 | text id; colours 0x0103) and running 0x200919 on it,
  whose opcode 8 draws the text with `draw_text_id` (so the l10n layer lays it
  out). Method: disassembly; confirmed by cf2-fntest (every register).
- Readable code calls ROM routines that have no readable version through
  `call_routine` (falls back to `Bus::call_rom`): 0x200919 for records with
  text, the pad tests, 0x25250F, 0x252368, 0x252273, 0x207A09 (sound). With
  the ROM's layout the ROM's own records are used; with a changed layout the
  readable code puts the cells on the map itself (`screens::put_panel`, the
  opcode-8 panel without text) or patches the copy at 0x64D6 (text records).
- `list.sort`'s tail (0x2534AF-0x253539) is ROM code inside the routine with
  no pushes of its own, so it is run with `Bus::call_rom` at the routine's own
  stack depth: XSP is raised past the routine's return address, whose slot the
  call's return address borrows and gets back. First tried as an ordinary call:
  cf2-fntest then flagged 4 dead-stack bytes (0x6BD8-0x6BDB) the callee's
  deeper frame wrote below the ROM's lowest SP. Confidence: confirmed.

### Sort order and translation (decision)

- No sort mode looks at a card's name: number order, BP, SP, ability kind and
  rarity, each with the cards seen before the unseen and ties in number order
  (above; checked against the ROM on 168 synthetic cases of `list.sort` and 24
  per mode: every tab, six seen/owned patterns, modes 0-4, 0x8F and an unset
  bit 7). So a pack that translates the names cannot change the order.
  Decision: the order stays the ROM's; there is no pack option to sort by name
  (nothing asks for it yet). Confidence: confirmed.
- Found while reading: 0x253707 is a sixth sort routine that is not in the
  mode table 0x2537ED and has no caller (byte scan for calls, calr and
  pointers): it places each card at the position given by record byte +0x33,
  and +0x33 is 0 for all 425 cards (`docs/formats.md`). A name order the
  developers did not finish (guess). It is the natural hook if a pack ever
  wants its own order: a per-card rank table from the pack in place of +0x33.
- The BP sort would leave out a seen character card whose BP is 0 or above
  15, and the SP sort one whose SP is above its start value; none exists:
  every character's BP is 1-15 and the SP ranges are 0-5 (SNK), 0-6 (Capcom),
  0-15 (AC), 0-10 (RE). Method: reading the 424 records; confidence:
  confirmed.

### Layout fields added

Through a small registration API in `layout.*` (announced edit, below): the
card fields are defined in `src/game/layout_cards.{h,cpp}` with ids from
`layout::COUNT` up (`kMaxFields` = 128), `layout::fields()` lists them after
the core fields, and `Table::check()` also runs `check_card_fields()`. A pack
sets them like any other field.

| Key | ROM | Range | Used by | ROM source |
|---|---|---|---|---|
| `card_list.name.tiles` (widened) | 8 | 1-16 | list.page, count_step: > 8 moves the count cells to 0x134 | 0x2522B4 |
| `card_album.name.tiles` (widened) | 8 | 1-16 | list.album_page: > 8 moves the count cells to 0x120 | 0x2522B4 |
| `hand.name.x` | 3 | 0-19 | cards.hand_list | record 0x21961F |
| `hand.top` | 3 | 0-14 | cards.hand_list (5 rows) | record 0x21961F |
| `hand.name.tiles` | 8 | 1-8 | cards.hand_list | table 0x21962D, H = 8 |
| `card_view.kind.x` | 1 | 0-19 | view_ability (kind icon, plane 1) | record 0x24E67C |
| `card_view.ability.x` | 2 | 0-19 (>= 1) | view_ability; the AC/RE label and the page-2 heading sit one column left | records 0x24E68A, 0x24E698, 0x24E6A6 |
| `card_view.ability.y` | 13 | 0-18 | the same, and the kind icon's row | the same |
| `card_view.ability.tiles` | 8 | 1-11 | ability name / 能力なし; the label and heading get 2 more (at most 12) | 0x24DF6B (H = 8), 0x24DEAB (HL = 0x0A0A) |
| `card_view.text.x` / `.y` | 1 / 15 | 0-19 / 0-18 | ability text (page 1) and profile (page 2) | record 0x24E6B4 |
| `card_view.text.cols` / `.rows` | 18 / 3 | cols x rows <= 54 | the same (tiles 0x60-0x95) | record 0x24E6B4 |

Checks between fields (`check_card_fields`): every area on the 20 x 19 screen,
the text area at most 54 tiles, the label column >= 0. The existing card list
checks (no overlap of name and count on plane 2) cover the wider names.
ROM-free unit test `test_card_layout` in `cf2-game-tests` (ROM values from the
records, the checks, a 12-tile name that fits and one that overlaps).

### Proof under the stress pseudo-locale (frames viewed)

- The stress pack (`work/l10n/pseudo.json`) makes the menus' help boxes type
  longer text, so A presses land on help pages instead of menu items and the
  deck building screen is never entered (frames 1,258-2,698 of the first try
  show the card menu). For the card screens a mixed pack keeps the sync
  pseudo-locale's widths for every string but the card texts:
  `tools/l10n/mix_pack.py work/l10n/pseudo-sync.json work/l10n/pseudo.json
  work/l10n/stress-cards.json --keys card. --ids 2000-2999` (new tool: card
  names and ability names, ability texts 2000+ and profiles 2500+ from the
  stress pack; 1,494 strings).
- New script `tests/inputs/cards_screens` (from deck_save's save: CONTINUE ->
  deck building -> count mode -> tab row -> button bar -> album -> card viewer
  both pages -> album page 2; 7,372 frames; long waits after every press).
- Runs (`CF2_GAME=all`, `cf2-gfx-shot --pin --lang PACK`, `CF2_LAYOUT=FILE`):
  `ja` (no pack), `stress` (stress-cards pack), `stresswide` (stress-cards and
  `work/cards/layout_wide.json`: list kind x 1, name x 2, 13 name tiles, count
  x 15; album number x 0, kind x 4, name x 5, 13 tiles, count x 18; ability 11
  tiles), `jawide`; story_duel: `duel_ja`, `duel_stress`, `duel_stresshand`
  (`hand.name.x` 2). Viewed:
  - `stress/f_002698`: deck list names cut at 8 tiles ("[ÿöøtz bätpm"),
    counts in place. `stresswide/f_002698`: the same names in 13 tiles,
    complete with their closing bracket ("[ÿöøtz bätpm äam]"), counts at
    column 15 correct (1/1, 2/2, 0/1 ...), kind icons at column 1.
  - `stresswide/f_003062`: count mode, the cursor row blank in its blink
    phase, the other rows intact; `f_003770` (after the count mode): every
    row intact (before the count_step rewrite this frame showed names drawn
    over counts).
  - `stresswide/f_005124`, `f_006340`: album rows "S004■[üälnfhl] 1",
    "S016●[ÿöøtz bätpm äam] 2" with 13-tile names and the count at column 18.
  - `stresswide/f_005508`: viewer page 1, ability name "[eät btighu
    øsïÿhük]" complete in 11 tiles, ability text wrapped over 3 rows of 18;
    `f_005892`: page 2 heading and profile text (3 rows, cut after row 3).
  - `duel_stress/f_005290`, `f_007210`: the hand list's 5 names in 8 tiles,
    cut; the frames are the same screens as `duel_ja` (the pack keeps the
    timing).
  Confidence: confirmed (frames viewed).
- Not changed by this work and still fixed (seen in the same frames): the
  card data panel's name under the picture (7 tiles, 0x24256B: "[pdø ää
  buxwrö"), the support label and names (0x24E0FD-0x24E28D: 11 and 8 tiles,
  already at the screen's right edge), the hand list box (its frame is 8
  tiles wide, so `hand.name.tiles` cannot usefully grow: `duel_stresshand`
  shows names moved one column left over the icon column), the sort label
  under the lists (0x2534AF, ROM).

### A changed layout keeps the game (wide layout, game level)

`cf2-gamecheck --game all --layout work/cards/layout_wide.json` (machine B
draws with the wide layout): `cards_screens` 7,429 ticks and `deck_save`
51,027 ticks compared, B never loses its place (the same tick count as the
run with no layout), busy VBlanks equal (1/1, 9/9), the save flash the same.
The differing ticks are the layout's own effect: in `deck_save` the first one
is tick 36,475, the CARD GET viewer after the won duel drawing its ability name
into tile 0xAA (K2GE 0xAAA0, `card_view.ability.tiles` 11), then the deck list
and album from deck-make on. Confidence: confirmed for what is listed (the
first reports); that every differing byte is display state was not listed
(likely).

## 2026-11-22 (wave 6: menus worker)

Goal: a language pack's `"layout"` object is loaded by the game (and checked by check.py
with the same rules), menu items get positions and widths that fit translated labels
(per-menu overrides or an automatic layout), and the yes/no and choice labels follow the
layout's columns. ROM layout exactly when no pack is loaded. Build dirs `work/build-menu`
(ROM-free) and `work/build-menu-recomp`; logs under `work/menu/`. Evidence for the l10n side
(rules, shots, walks): docs/notes-l10n.md, wave 6.

### Where the menu code is (no new ROM routine to rewrite)

- Every 0E menu record is drawn by the renderer's menu handler 0x2061E2 (inside
  `text.draw_text` 0x205FE2, reached by `jrl Z,0x2061E2` at 0x20602B; readable since wave 2
  as `text_render.cpp` `menu()`), and moved over by the dialogue box's cursor code: 0x205CAE
  (move: the lowest pressed direction indexes the item's 4 link bytes), 0x205D1A / 0x205E94
  (draw / erase the cursor tile at (x - 1, 2y)), readable since wave 4 as
  `dialogue.cpp` `move_cursor` / `draw_cursor_at` / `erase_cursor`, run by the registered
  step `dialogue.prompt_input` 0x205C72. Method: the linear disassembly's only readers of
  0x4174 / 0x4178 are 0x205CBD-0x205EA3 and 0x206138-0x2062FB (the yes/no handler 0x206106,
  menu 0x2061E2, choices 0x2062A4). Confirmed. The menus of the main menu (pictures, task
  0x246AA7), the CARD MENU (text 41) and the deck build choice (text 44) are not 0E records:
  their cursors are the screens' own (record +0x38). Confirmed (cf2-menu-walk never stops
  there).
- So this wave adds no ROM routine override: `src/game/menu.*` is the menu record as data and
  the layout rules (pure functions, ROM-free tests), the loader writes a laid-out menu's
  numbers into its record in the overlay, and the existing readable renderer and cursor code
  read them. No `routines_menu.cpp` (nothing to register); `routines.{h,cpp}` untouched.

### What changed in the readable code (all pack-only but the choice column)

- `text_render.cpp` `choices()` (0x2062A4): the labels' column is `layout::get(CHOICE_X)`
  (ROM 2, the old constant), labels get `width - x` tiles, each reports `x + tiles`.
- `yes_no()` (0x206106): with a layout whose `prompt.yes_no*` differs from the ROM's, the
  label's two words are drawn at the layout's columns (`yes_no_words`, ROM label split at
  its 0x40 blanks, a pack label at its `{col:}`); otherwise as before.
- `menu()` (0x2061E2): for a translated menu the layout laid out, each label is clipped to
  `min(area - pos, width)`; ROM menus and menus no layout touched: unchanged.
- `layout.*`: `menu.auto`, `menu.<id>` overrides, constraints as data, `schema_json()`,
  column lists; `l10n.*` (layout part): `read_layout`, `note_menu`, `lay_out_menus`,
  `columnize`, the pack's table becomes active with the pack.

### Verification (wave 6, 2026-11-22, tree with the other workers' changes)

| Check | Result |
|---|---|
| `ctest` work/build-menu, work/build-menu-recomp | 44/44, 44/44 at 18:08; work/build-menu 46/46 at 19:40 (two new tests of other workers) (new here: menu_schema, menu_constraints, menu_cases, menu_vectors, menu_loader, menu_columns, menu_prompt, layout_python) |
| `cf2-verify` story_duel.txt, no overrides | LOCKSTEP OK, 47,400 frames |
| `cf2-gamecheck --game all --poison`, no pack, no exclusion (`tools/game/verify_all.sh gamecheck`, work/menu/v3) | same game, 0 differing ticks, busy VBlanks equal: story_duel 47,353 ticks, deck_save 51,027, reload 3,259, tutorial 8,923, capcom_duel 47,513, free_battle_win 39,915, glossary_options 10,286, world_map 15,788, story_duel2 41,211 |
| `cf2-fntest` all routines, the nine scripts (work/menu/v2) | 0 failures but the known `task.run_list` BIOS/flash entries (17 of 265,289) |
| `cf2-menu-walk`, nine scripts, Japanese (readable code) | 47 menu/prompt records walked (13 distinct), 137 of 137 reachable items reached, 170 presses, 0 mismatches |
| `cf2-menu-walk`, nine scripts, stress + `menu.auto` | 40 walked (11 distinct: text 800, 1200, 1201, 1204-1207, 5001, 6201, yes/no 0x2061B2 / 0x2061BE), 123 of 123 reached, 156 presses, 0 mismatches |

Per-routine rows (the routines whose code changed or that run the menus; the nine scripts;
captured entries and failures from cf2-fntest, game-level calls from cf2-gamecheck):

| Routine | Address | Captured entries | Failed | Synthetic | ROM states/entry | Charged/entry | Game-level calls |
|---|---|---|---|---|---|---|---|
| text.draw_text (menus 0x2061E2, yes/no 0x206106, choices 0x2062A4) | 0x205FE2 | 4,435 | 0 | 2,184 (0 failed) | 2517.2 | 2423.7 | 1,079 |
| text.draw_text_id | 0x205FDD | 825 | 0 | - | 5302.9 | 5227.5 | 627 |
| dialogue.prompt_input (cursor 0x205CAE / 0x205D1A) | 0x205C72 | 41,163 | 0 | - | 691.9 | 824.5 | 52,553 |
| dialogue.answer_delay | 0x205E1D | 703 | 0 | - | 21.9 | 25.6 | 288 |
| dialogue.answered_yes | 0x2068A4 | 7 | 0 | - | 45.0 | 25.0 | 7 |
| dialogue.answered_no | 0x2068BA | 850 | 0 | - | 22.4 | 25.0 | 850 |
| dialogue.setup_window | 0x2055E9 | 919 | 0 | - | 498.8 | 535.7 | 987 |

Bot scripts (same checks, work/menu/v4, v5, v2; 19:35, other workers' long runs sharing the
machine): `cf2-gamecheck --game all --poison` same game, 0 differing ticks, busy VBlanks
equal: bot_fresh_grind 163,053 ticks, bot_rooftop 135,653, bot_shop 100,053, bot_zett
44,750, bot_place8 44,055, bot_vanguard 94,055. cf2-fntest all routines: bot_grind, bot_place8, bot_rooftop,
bot_shop, bot_vanguard, bot_zett: 0 failures but the known `task.run_list` entries.
Still running when this was written: gamecheck of bot_grind, bot_story, bot_trade (`work/menu/v4/gc_bot_grind.log`, `work/menu/v5/gc_*.log`), fntest of
bot_story, bot_trade (`work/menu/v2/`).

### Mutation check (wave 6, menus)

`tools/game/mutate.py --muts tools/game/muts_menu.txt` (MUT_TREE=work/menu/mut/tree,
MUT_BUILD=work/build-menu-mut). `mutate.py` now also builds and runs `cf2-menu-tests` as a
unit test. 30 mutations of the menu model, the layout table, the loader's layout part, the
column lists and the renderer's menu/prompt/choice code: 30 caught (27 by the ROM-free unit
tests, 3 by cf2-fntest on reload: the choices' lower row, the menu abort column, menu row 2).
Two were missed on the first run (the label clipped to its width; "yes" cut before the "no"
cursor: the tests' labels were too short to need it); the tests were made to need them and
both are caught now. One was dropped as equivalent after a fix (an unreachable item's width:
both rules now take its room on the row).

Finding (mutate.py, kept): a mutation run with routines `all` on a script where
`task.run_list` has its known BIOS/flash failures makes cf2-fntest exit 3 every time, so the
mutation counts as CAUGHT whatever it changed. The built-in entries "2 choices one row lower",
"menu abort column", "menu row 2", "yes/no cursor" and the others with `reload, all` are
affected; the menus list uses `text,dialogue,window` (re-run of three of them with those
routines: caught by cf2-fntest, exit 3 from a text routine).

### Edits to shared files (wave 6, menus)

- `src/recomp/recomp.cmake`: `src/game/menu.cpp` in `cf2_game`; `cf2-menu-tests` and its
  tests (`menu_*`, `layout_python`); `cf2-menu-walk` (with CF2_ROM).
- `tools/game/mutate.py`: builds/runs `cf2-menu-tests` too; the built-in "choice width +2"
  pattern follows the new `+ x`.
- `src/game/text_render.cpp`, `src/game/l10n.*`, `src/game/layout.*`: only the menu /
  prompt / layout parts (the names worker's typed-name hook and the cards worker's card
  fields were kept as they were).
- Not edited: `CMakeLists.txt`, `src/game/routines.{h,cpp}`, `src/game/dialogue.*`.

### Open issues (wave 6, menus)

1. The schema test fails whenever another worker adds or changes a layout field without
   running `cf2-menu-tests --write-schema` (by design: the schema must follow the code).
2. The cards worker's cross-field checks are code (`check_card_fields`), not
   `layout::constraints()` data, so check.py checks only their ranges.
3. Menu layout is done at load time for an 18-tile window and never changes rows (the
   menu area's height is known only at draw time); long 2-column labels are cut.
4. The glossary / CARD MENU / build choice cursors are ROM code with fixed columns (0x250343
   with record 0x247FA8, the screens' cursors): their columns are not layout fields yet.

### Edits to shared files (wave 6, cards worker)

- `src/game/layout.h`, `layout.cpp` (owned by the menus worker this wave;
  minimal): the registration API above (`kMaxFields`, `card_fields()`,
  `check_card_fields()` declarations; `m_v[kMaxFields]`; `fields()` appends
  `card_fields()`; `check()` ends with `check_card_fields()`), and
  `kMaxNameTiles` 8 -> 16 for `card_list.name.tiles` / `card_album.name.tiles`.
- `src/recomp/recomp.cmake`: one `target_sources(cf2_game ...)` line for
  `card_screens.cpp`, `card_sort.cpp`, `layout_cards.cpp`.
- `src/apps/cf2-fntest/game_tests.cpp`: the name-tile limit check 9 -> 17,
  new `test_card_layout`.
- `src/apps/cf2-fntest/main.cpp`: synthetic cases for the sort modes, sort,
  page counts, tab first card and page number (every tab x 6 seen/owned
  patterns x the modes).
- `tools/game/mutate.py`: the "owned flag bit" mutation's file moved from
  `routines_screens.cpp` to `screens.cpp` (the count cell moved there).
- No edit to `routines.h`/`routines.cpp` (the new routines are in
  `routines_screens.cpp`'s list), `hooks.txt` or `CMakeLists.txt`.
- New: `src/game/card_screens.*`, `card_sort.*`, `layout_cards.*`,
  `tests/inputs/cards_screens.steps/.txt`, `tools/game/tiles_used.py`,
  `tools/game/mutations_cards.txt`, `tools/l10n/mix_pack.py`.

### Open issues and next systems (cards)

1. Fixed and not yet layout fields (seen in the stress frames): the card
   data panel under the picture (0x24256B, about 360 instructions: name in 7
   tiles at the panel's tile base, BP/SP glyphs, the AC/RE branches at
   0x242768/0x242819; used by the viewer and the duel), the support panel
   (0x24E0FD-0x24E28D: label text 0x23 in 11 tiles at (9, 7), three partner
   names in 8 tiles at (12, 8), both already reaching the right edge), the duel
   message rows that start with a card name (0x23A3F3/0x23A427: 7 tiles,
   0x23B842: 8 tiles + text 0x3F1 in 10: the rows are full at 18 tiles; the
   ROM already places what follows after the tiles the name used).
2. The other card lists that share the cells with 8-tile names and the deck
   list's map records 0x251F1A-0x251F43: the page at 0x2526F3 (called from
   0x24A9E3-0x24ABC2; count cell 0x2529E7, page set-up 0x2529B1) and the
   name-cell callers 0x252833, 0x252BDF, 0x252CBE, 0x252E00, 0x252F81,
   0x2530AF, 0x2532C6 (shop, trade machine and deck view lists; not reached
   by the nine scripts, the bot scripts may reach them). They keep the ROM's
   layout (no field changes them), so a wide `card_list.*` layout widens the
   deck list only.
3. `card_list.top` is still fixed: the cursor sprite (the generic cursor task
   0x250E7E, its rows from the list record) and the sort label / mode icon
   under the list (ROM tail 0x2534AF of `list.sort`: 0x2048F8, 0x2033D2,
   0x206B30) are drawn at fixed rows.
4. The deck building button bar: text 51 is a plain 16-tile label
   (けってい at 0, やめる at 6, くずす at 11) at (3, 1) in tiles 0xA8.. (record
   0x249CF1); its cursor is the generic cursor task 0x250E7E set up from the
   block 0x249CFF (0x250343), not from the text, so the cursor columns are not
   yet a layout field. A pack can re-space text 51 with `{col:N}` only if it
   keeps the items at 0, 6 and 11.
5. Not readable yet: the page arrows 0x253323/0x25335A, tab switching (the
   tab-row step 0x24910A), the hand list box (its frame is 8 tiles wide).
6. (Closed in this wave.) The viewer's AC/RE and no-ability paths
   (0x24DE84-0x24DEDB, 0x24DF4C, 0x24E00A) are reached by no script; new
   synthetic cases run both pages for every card 1-424 (`cf2-fntest
   --synthetic` on reload, `--routines cards,text.draw_text`): 424 + 424
   cases, 0 failed. Confidence: confirmed.

## 2026-11-22 (wave 6: names worker)

The name entry screen (player name, deck names) as readable routines with the
ROM's register results, the language pack's name entry screen, and typed names
drawn with the pack's characters. Build dirs `work/build-names` (cf2-fntest,
unit tests) and `work/build-names-recomp` (cf2-gamecheck, cf2-l10n-shot). Logs
under `work/names/`. Screen structure, capacity and saves: docs/notes-gfx.md
("Name entry: the screen", "capacity and saves"); for pack authors:
docs/l10n.md ("Name entry").

### Routines (`src/game/routines_names.cpp`, group `names`)

Each leaves every register as the ROM routine does (only F is declared unused);
the ROM calls inside go to the readable versions (draw_text, draw_text_id,
string_address, fill_run) or to the ROM (the display command list 0x200919).
Method: disassembly of 0x247765-0x2479F8 and 0x2508AB-0x250A9A
(`work/names/d_2479.txt`, `d_2503.txt`, from `work/data-dasm/linear.txt`);
confidence: confirmed by both checks below unless marked.

| Routine | Address | What it does | With a pack |
|---|---|---|---|
| names.select | 0x2508AB (+ 0x25098F) | editor, every frame: A on the grid enters cell B = byte B + B/17 of the page string at the cursor (over the last character when full), remembers page and offset (+0x6C/+0x76), redraws (draw_text 0x6516, tile 0x88, 10 tiles), places it (0x2509D0), moves the cursor on up to the maximum; cells 0x45/0x46 on the kana pages replace the last character by its voiced / semi-voiced form (tables 0x247A08/0x247A18, 0x40 = none); otherwise (0x25098F) B deletes the last character, and on an empty name sets +0x37 = 2 when +0x58 bit 4 is set | `names::type` / `names::erase` (Editor, Hangul composition), the cell from the pack's page |
| names.place | 0x2509D0 | the mode's underline (display list at 0x250A26 + offset) and C = name length tiles from tile 0x88 at map cell (2, 2) (fill_run); B = 0x0B minus the bytes read | C = the tiles the drawn name takes; the editor cursor (+0x50) = that, or the maximum when the bytes are full (the grid cursor then goes to END as in the ROM) |
| names.page | 0x247931 | name entry task, every frame: A on page line item 0/1 turns the page (mod 3), draws the page string (tile 0x98, 68 tiles in rows of 17) and the page line (text 19 + page, tile 0xF0, 16 tiles) | the pack's pages (any number) and labels (`names::draw_grid`, `draw_labels`) |
| names.length | 0x2477A1 | B = the mode's maximum (0x2477D1: 5, 10, 4, 5) less trailing 00 and 0x40 bytes; 0 = END refused | the same (pack spaces are 0x40) |
| names.store_player | 0x2477D5 | copies B bytes of 0x6516 to 0x42C0, 00-padded to 5, 00 at 0x42C5 | also writes the tag at 0x42C6 |
| names.default | 0x247765 | clears 0x6516 (11 bytes), copies speaker name 3001 + (+0x50 & 1) + RAM 0x5AF0 (at most 10 bytes) | that name's translation, if the pack stores it in 5 bytes; else empty |
| names.find_cells | 0x250A46 | editor opening: each buffer character's page (grid string / 3 of the 7 at 0x247A28) and offset, for the voicing marks | unchanged (unused by the pack path) |

Also with a pack: `names::draw_text_hook` (first line of `text::draw_text`)
replaces the two draws the ROM makes when the screen opens (page 0 string
0x247A56 through display list 0x247A48, text 19 at 0x2478B5) by the pack's grid
and page line; the text renderer's decode hook (`Renderer::typed_name`, in
`text()`, `name()`, `name_tiles()` and `draw_part()`) draws typed names with the
pack's characters (`names::typed`: the entry buffer, the player's name when its
tag matches, deck names, the deck label's name part).

Not rewritten (bounded): the cursor movement. It is the generic grid / item
cursor code (0x250636/0x250748 with helpers 0x2507F5, 0x251064-0x25110F), shared
by other menus (descriptors 0x247996/0x2479A0 only give it the sizes); the pack
grid uses it unchanged on the ROM's 4 x 17 cells (docs/l10n.md: at most 4 rows of
17 cells per page). Also ROM: the screen's task steps 0x2477FA-0x24790D (creation,
END/cancel handling: 0x2478D6 checks +0x37 == 2 and END with a non-zero length),
the "stop entering?" / "is this OK?" prompts (dialogue routines), OPTION to END.

Modes: 0 (player name, story 0x247697) and 1 (deck name, CARD MENU -> DECK NAME,
0x24A452) are the only callers of 0x2477FA; modes 2 and 3 (4 and 5 bytes) are in
the tables but unused (guess: no caller found by grep of `lda XIX,0x2477fa`).

### New scripts

`tests/inputs/name_entry_rom` (fresh cart: delete, type, voicing with and
without a form, は→ば→ぱ, page line both ways, full, END) and
`name_entry_deck` (the deck_save save: deck 1's name, B on an empty name, voicing,
past 10, delete, page line, OPTION, END); the pack scripts `name_entry_latin`,
`name_entry_hangul`, `name_entry_deck_latin` (with `lang/names-*.json`) and the
shared tail `name_entry_story_tail.steps`. `tools/game/verify_all.sh` runs
`name_entry_rom` on a fresh cart and `name_entry_deck` from the deck_save save
when named; `tools/game/mutate.py` the same.

### Verification (wave 6, names)

Function level: `cf2-fntest --routines all` (every routine; `work/names/v3/fn_*`
for the committed scripts and the bot scripts, `work/names/v4/fn_name_entry_*` for
the new ones; final code: `work/build-names/mut/cf2-fntest`, built from a copy of
the tree after the mutation run). Game level: `cf2-gamecheck --game all --poison`
(`work/names/v4/gc_*`). Lockstep: `cf2-verify` story_duel 47,400 frames, no
overrides: LOCKSTEP OK. Confidence: confirmed.

| Routine | Address | Captured entries (name_entry_rom / name_entry_deck / story_duel) | Failed | ROM states/entry (rom, deck) | Charged/entry (rom, deck) | Game-level calls (rom / deck) |
|---|---|---|---|---|---|---|
| names.select | 0x2508AB | 1,285 / 2,171 / 109 | 0 | 72.8, 74.2 | 68.9, 70.8 | 1,285 / 2,171 |
| names.place | 0x2509D0 | 13 / 18 / 3 | 0 | 568.0, 609.1 | 546.8, 619.9 | 1 / 1 |
| names.page | 0x247931 | 1,286 / 2,172 / 110 | 0 | 65.8, 36.3 | 65.8, 36.3 | 1,286 / 2,172 |
| names.length | 0x2477A1 | 1 / 1 / 1 | 0 | 110.0, 68.0 | 110.0, 68.0 | 1 / 1 |
| names.store_player | 0x2477D5 | 1 / 0 / 1 | 0 | 105.0 | 110.0 | 1 / 0 |
| names.default | 0x247765 | 1 / 0 / 1 | 0 | 284.0 | 289.0 | 1 / 0 |
| names.find_cells | 0x250A46 | 1 / 1 / 1 | 0 | 13,264, 23,816 | 13,094, 23,637 | 1 / 1 |

(Game-level calls of names.place are lower: the readable select/delete call it in
C++.) Every other routine: 0 failures in every script but `task.run_list`, the
known BIOS/flash entries of cf2-fntest's ROM calls (1-7 per script, the same
counts as wave 5: story_duel 3, deck_save 5, capcom_duel 3, bot_rooftop 3,
bot_grind 7, 1 in each new script). bot_trade's cf2-fntest run was still going
when this was written.

| Script | cf2-gamecheck --game all --poison | Ticks compared | Busy VBlanks A/B | Save flash |
|---|---|---|---|---|
| story_duel | same game | 47,353 | 7/7 | same |
| reload | same game | 3,259 | 7/7 | same |
| deck_save | same game | 51,027 | 9/9 | same |
| capcom_duel | same game | 47,513 | 7/7 | same |
| bot_rooftop | same game | 135,653 | 5/5 | same |
| name_entry_rom | same game | 2,390 | 2/2 | same |
| name_entry_deck | same game | 3,855 | 1/1 | same |

Single-tick tearing (not counted): 1, 0, 3, 1, 1, 0, 0. These are the scripts that
reach the name entry routines (coverage of the cf2-fntest runs: story_duel,
deck_save, capcom_duel, bot_rooftop and the two new ones; no other committed or
bot script enters them) plus the reload gate. ctest: 46/46 in
work/build-names-recomp after adding `name_entry_pack`; in work/build-names three
tests of other workers' files fail on binaries built mid-change (bot_reaction,
bot_ability: "no suite"; menu_schema: stale schema file), not touched here.

### Mutation check (names)

`tools/game/names_mutations.txt` (19 mutations, run with
`MUT_TREE=work/names/mut/tree MUT_BUILD=work/build-names/mut tools/game/mutate.py
--muts tools/game/names_mutations.txt --only ...`): 18 caught by cf2-fntest
(name_entry_deck, name_entry_rom), 1 missed: "cancel flag bit" (bit 4 -> bit 5 of
the editor's +0x58), unshowable: the descriptors set +0x58 to 0x00 or 0xFF only.
Register-only mutations caught: W left as the cell's column (select) and B left
by the length count (place). A first attempt ran two copies of the tool at once
by mistake (shared scratch tree: "does not build" and false misses); the numbers
here are from one run plus a rerun of the two affected entries alone
(`work/names/mut_run3.log`, `mut_rerun.log`). Confidence: confirmed.

The pack path is checked by ROM-free unit tests (`cf2-gfx-tests`
`name_entry_screen`, `name_entry_pack`: decomposition, editing a stored name,
the grid limits, the tag, typing/erasing/replacing in the buffer, typed-name
decoding of the buffer, player name (tag on/off/changed), deck name and deck
label, the grid's tiles) and by viewed frames (`work/l10n/shots/wave6/names/`).

### Pack screens and names shown (viewed)

`work/l10n/shots/wave6/names/` (cf2-l10n-shot `--pin`):
- `latin_entry.png`: default name "Riku" (the pack's text.3001), the ABC/abc
  pages, "Ann", "is this OK?" (name_entry_latin frames 700-1250).
- `hangul_entry.png`: "리쿠", jamo composing to 한, 한ㅂ, 한별 (name_entry_hangul
  frames 700-1550).
- `names_shown.png`: "Ann" in dialogue (frame 1600) and on the duel plate
  (8000); "한별" in dialogue (2200) and on the duel plate (7000).
- `save_screen_compat.png`: DATA SAVE screen (reload.txt frame 700) for the Latin
  pack's save with / without the pack ("Ann" / "A" + kana), the Hangul pack's save
  with / without ("한별" / kana), the ROM save with each pack ("リクトああ").
- `deck_latin.png`, `deck_label_translated.png`: deck name "CF2" on the Latin
  grid, the deck list "CF2 デッキ" and, with `ram.248FD5` = "{part} Deck",
  "CF2 Deck" (`work/names/names-latin-label.json`).
- `rom_entry.png`, `deck_rom.png`: the ROM screen in the two ROM scripts.
- Out-of-area check: `cf2-l10n-shot --audit` over 10,000 frames of each pack
  script: 0 cells outside their area.

### Edits to shared files (names)

- `src/game/text_render.cpp`: `#include "names.h"`, `typed_pieces()`, the
  `typed_name()` member and its calls at the start of `text()` and `name()`, in
  `name_tiles()` and `draw_part()`, and `names::draw_text_hook` at the top of
  `draw_text()`.
- `src/game/l10n.h/.cpp`: `#include "name_entry.h"`, `Language::names()`, the
  `m_names`/`m_has_names` members and the `"name_entry"` read in `build()` (a bad
  object is reported in `report().messages` and keeps the ROM grid).
- `src/game/routines.h/.cpp`: `name_routines()` (one line each).
- `src/recomp/recomp.cmake`: `names.cpp`, `routines_names.cpp` in `cf2_game`.
- `tools/gfx/gfx.cmake`: test names `name_entry_screen`, `name_entry_pack`.
- `tools/l10n/shot/main.cpp`: `--save-out PATH` (writes the save flash at the
  end; for the save compatibility runs).
- `tools/game/verify_all.sh`, `tools/game/mutate.py`: `name_entry_rom` runs on a
  fresh cart, `name_entry_deck` gets the deck_save save.

### Open issues (names)

1. Cursor movement is the ROM's generic grid code: a pack page is limited to
   the 4 x 17 grid; rows of other lengths or more rows need that code
   rewritten (0x250636, 0x251064-0x25110F).
2. Deck names have no tag byte: with a Hangul pack a kana deck name from a ROM
   save may decode as syllables (Latin packs fall back to kana, as their codes
   stop below most kana bytes).
3. A pack grid cell draws one character in one tile: glyphs wider than 8 pixels
   are cut.
4. The grid cell that enters a space shows U+2423 only if the pack font has it
   (cf2mono8 does not: `_` instead).
5. docs/text-graphics.md ("Name entry", Status) and the first lines of
   docs/l10n.md still say the screen is not replaced (not this worker's
   sections).

### Verification (wave 6, cards worker, 2026-11-22)

Method: `BUILD=work/build-cards BUILD_RECOMP=work/build-cards-recomp
tools/game/verify_all.sh fntest` (`OUT=work/cards/v1`: the nine scripts and
bot_grind, bot_place8, bot_rooftop, bot_shop, bot_story, bot_trade,
bot_vanguard), then `verify_all.sh gamecheck` on the nine scripts and the bot
scripts (`OUT=work/cards/v2`; started separately so the long bot fntest runs
did not hold it up), plus both checks on `cards_screens` (from deck_save's
save). Table: `tools/game/fn_table.py work/cards/vt` (the v1 fntest logs and
the v2 gamecheck logs together). Captured entries sum every fntest script;
game-level calls sum the gamecheck logs that had finished when the table was
made (the nine scripts, cards_screens, bot_place8). Confidence: confirmed.

| Routine | Address | Captured entries | Failed | Synthetic | ROM states/entry | Charged/entry | Game-level calls |
|---|---|---|---|---|---|---|---|
| list.number_text | 0x2182B1 | 24,347 | 0 | 272 (0 failed) | 496.8 | 560.0 | 737 |
| list.name_cell | 0x2522AD | 7,208 | 0 | 464 (0 failed) | 856.8 | 643.1 | 0 |
| list.in_deck_count | 0x252315 | 5,526 | 0 | 464 (0 failed) | 32.0 | 40.0 | 0 |
| list.count_cell | 0x2522C9 | 5,526 | 0 | 464 (0 failed) | 1946.0 | 1860.0 | 0 |
| list.album_count_cell | 0x252672 | 1,612 | 0 | - | 994.0 | 880.0 | 0 |
| list.kind_cell | 0x252326 | 7,208 | 0 | 464 (0 failed) | 295.6 | 82.1 | 0 |
| list.row_item | 0x2533B3 | 5,242 | 0 | 464 (0 failed) | 46.0 | 60.0 | 0 |
| list.rows_reset | 0x2533CA | 1,406 | 0 | 464 (0 failed) | 24.0 | 30.0 | 6 |
| list.rows_add | 0x2533D4 | 10,351 | 0 | 464 (0 failed) | 25.0 | 30.0 | 18 |
| list.page | 0x251E76 | 722 | 0 | - | 41656.6 | 42500.4 | 12 |
| list.album_page | 0x25253F | 612 | 0 | - | 31486.5 | 30812.8 | 161 |
| list.sort | 0x25347A | 1,339 | 0 | 168 (0 failed) | 1504.6 | 1742.6 | 0 |
| list.by_number | 0x25353A | 467 | 0 | 24 (0 failed) | 1598.2 | 1482.1 | 0 |
| list.seen_then_unseen | 0x253558 | 0 | 0 | 24 (0 failed) | - | - | 0 |
| list.by_bp | 0x25359E | 0 | 0 | 24 (0 failed) | - | - | 0 |
| list.by_sp | 0x253619 | 0 | 0 | 24 (0 failed) | - | - | 0 |
| list.by_kind | 0x253698 | 0 | 0 | 24 (0 failed) | - | - | 0 |
| list.by_rarity | 0x25377E | 0 | 0 | 24 (0 failed) | - | - | 0 |
| list.pages | 0x252233 | 722 | 0 | 24 (0 failed) | 2174.1 | 2036.3 | 0 |
| list.album_pages | 0x252626 | 612 | 0 | 24 (0 failed) | 99.0 | 90.0 | 0 |
| list.tab_first | 0x253445 | 1,339 | 0 | 24 (0 failed) | 38.0 | 40.0 | 0 |
| list.page_number | 0x2533FD | 1,339 | 0 | 24 (0 failed) | 1733.0 | 1840.0 | 0 |
| list.count_step | 0x251F44 | 3,462 | 0 | - | 1144.6 | 1074.0 | 448 |
| cards.hand_list | 0x2195C9 | 1,075 | 0 | - | 23243.6 | 23155.2 | 278 |
| cards.view_ability | 0x24DE7D | 368 | 0 | 424 (0 failed) | 12569.5 | 12714.2 | 242 |
| cards.view_profile | 0x24DFEB | 341 | 0 | 424 (0 failed) | 16601.1 | 16914.1 | 220 |

- Game-level calls of 0 for routines the scripts reach: the readable pages
  call them in C++ directly (`call_routine` finds the readable version), so
  the override does not count them; their ROM callers are the pages.
- No script changes the sort mode (by_number is the only mode captured; the
  sort runs 1,339 times, 467 of them sorting, the rest returning because +0x4B
  bit 7 is clear); modes 1-4 are checked by the synthetic cases only.
- Every other routine of the table (text, dialogue, display, task): the
  same as wave 5, 0 failures except `task.run_list` 50 of 2,196,621 entries
  (1-13 per script), all the known BIOS/flash-state limit of cf2-fntest's ROM
  calls.
- The synthetic numbers for the viewer pages come from a separate run
  (`--routines cards,text.draw_text --synthetic` on reload, after the cases
  were added; `work/cards/fn6_reload.log`).
- Game level (`--game all --poison`, no exclusion): the same game, save flash
  the same, busy VBlanks equal in A and B: story_duel 47,353 ticks, deck_save
  51,027, reload 3,259, tutorial 8,923, capcom_duel 47,513, free_battle_win
  39,915, glossary_options 10,286, world_map 15,788, story_duel2 41,211,
  cards_screens 7,429, bot_place8 44,055, bot_shop 100,053, bot_rooftop
  135,653 (deck building by the bot: count mode changes included).
  (bot_vanguard, bot_story and bot_grind were still running when this was
  written: `work/cards/v2/gc_*.log`.)
- `cf2-verify` (no overrides) story_duel 47,400 frames: LOCKSTEP OK.
  `ctest`: 34/34 in work/build-cards and work/build-cards-recomp (snapshot);
  the shared working tree with every worker's files as of 19:30 builds
  (`work/build-cards/integ`) and passes 46/46.

### Mutation check (wave 6, cards)

`tools/game/mutate.py --muts tools/game/mutations_cards.txt` (30 new
mutations) plus the 10 older list/number mutations, run on the snapshot
(`MUT_TREE=work/cards/mut/tree MUT_BUILD=work/build-cards/mut`; log
`work/cards/mut1.log`). Results when this was written (the run was slow: four
workers' verifications shared the machine):

| Mutation | Result |
|---|---|
| leading blank, number terminator | caught (unit tests) |
| owned flag bit (path fixed), kind icon index | caught (reload) |
| page: display order, 8 rows, kind map entry, count tiles cleared, name tile stride | caught (deck_save) |
| page: XIY past the record | missed (equivalent, as in wave 5) |
| cards: counts moved at 8 tiles, count cell stride, count cell slash, album count seen bit, album count tiles | caught (deck_save) |
| cards: count mode blink period, count mode blank name | caught (deck_save) |
| cards: count mode at most owned, count mode sound, count mode owned limit | missed on deck_save: no deck_save input changes a count in the count mode (its LEFT/RIGHT presses are in the list); the bot scripts do (count_step: 3,462 entries, 0 failed) but the mutations were not run on them |

| cards: hand first shown, hand colours | caught (story_duel) |

The remaining 18 (hand 5 rows, viewer, sort, pages, tabs, layout checks) had
not finished; their results are in `work/cards/mut1.log` when the
run ends.

## 2026-11-23 (wave 7: layouts worker)

Goal: the layouts still fixed in ROM code become pack-controllable layout fields
(ROM value as default). Build dirs `work/build-lay7` (ROM-less: cf2-fntest, unit
tests) and `work/build-lay7-recomp` (CF2_ROM: cf2-gamecheck, cf2-verify,
cf2-gfx-shot); logs under `work/lay7/`, screenshots under
`work/l10n/shots/wave7/layouts/`. Done: the card shop / trade machine list
(item 2) and the deck building button bar's cursor (part of item 4). Not done:
items 1, 3, 5 and the rest of 4 (analysis below, under "Still fixed").

### Which list the shop and the trade machine use (method)

- `ngpc-run --coverage` of the first 40,000 frames of `bot_trade` (from
  `work/bot/place8b_1.sav`; `work/lay7/bot_trade40k.cov`) and the committed
  `work/bot/cov/bot_shop.cov`: the card shop (bot_shop frame 92,192, bot_trade
  11,403) and the trade machine's CHANGER list (bot_trade 15,300-15,800, frames
  viewed) are both page 0x252C64 (called from 0x24BE72), with the count steps
  0x252D66 (234 calls from 0x24BAFF) and 0x252E81 (78 calls from 0x24BF7A) whose
  shared tail is 0x252DE3 / 0x252DE9. The pages 0x2526F3, 0x252856, 0x252B85,
  0x252F27 and the step 0x252799 are reached by neither (no T record).
  Confidence: confirmed for these two scripts.
- The list pages of the card screens (calls of 0x253445 and 0x25347A at the
  start, `work/lay7/d_list.txt`): 0x251E76 deck list, 0x25253F album (both
  readable since wave 5/6), 0x2526F3 (8 rows, the deck list's map records
  0x251F1A-0x251F43, count cell 0x2529E7, count step 0x252799 with a 6-card room
  check 0x252A7D), 0x252856 (6 rows, records 0x2528F5/0x252903/0x252911),
  0x252B85 (8 rows, records 0x251F28/0x252618/0x251F1A), 0x252C64 (shop, 5 rows),
  0x252F27. Which screens the unreached ones belong to: not found (guess: the
  other trade machine modes).

### Routines (all register-exact with the ROM's layout)

| Routine | Address | What it does (from the disassembly) |
|---|---|---|
| list.shop_page | 0x252C64 | `screens::shop_page`: 0x253445, 0x25347A, E = 5 -> 0x2529B1 (page count / clamp), 0x253323 (page arrows), 0x2533FD (page number); blanks the names (0x160, 5 x n tiles, glyph 0x40), the counts (0x1A0, 25 tiles) and the kinds (0x1E0, 5, transparent 0x20); rows reset 0x2533CA, 0x253399, 0x252286 (C = 5: the page's first index); then for each owned card of the tab in display order (0x66EC; owned 0x64F6 + card), until 5 rows: name 0x2522AD, the count cell by +0x41 (7 or 8: 0x252C2B copies owned, 2 tiles at 0x1A0 + 2 * row; else 0x2529E7 "chosen (0x510E) / owned", 5 tiles at 0x1A0 + 5 * row), kind 0x252326, 0x2533B3, 0x2533D4; then the map: records 0x252D2E (names, (3, 3), plane 2), 0x252D3C or 0x252D4A (count (13, 3) / copies (16, 3)), 0x252D58 (kinds (2, 3), plane 1), and 0x2533DD |
| list.shop_blink | 0x252DE3 | the tail both shop count steps jump to: when the timer +0x0E is 0, redraw the cursor's row (from 0x252DE9); then +0x0E += 1, above 0x10 -> 0 and +0x0F ^= 1 |
| list.shop_blink_redraw | 0x252DE9 | the row of the card under the cursor (0x249053 - first card; row = +0x38): drawn while +0x0F = 0 (0x2529E7 in every mode, 0x2522AD, 0x252326), blank while 1 (0x25200A / 0x25201C / 0x25202E: 5, 8, 1 tiles); then the timer as above |
| cursor.setup | 0x250343 | `cursor::setup`: copies the 8-byte descriptor at XIX into the cursor task record XIY: +0/+1 -> +0x52/+0x53 (cols, rows), +2/+3 -> +0x56/+0x57 (item 0's position in pixels), +4/+5 -> +0x54/+0x55 (step in tiles), +6 -> +0x58, +7 -> +0x0E; XIX + 8, WA pushed/popped. The deck building button bar's descriptor 0x249CFF (3 x 1 from (16, 8), step 6, set up at 0x249370 after the bar's text 0x33 and record 0x249CF1) takes its position and step from the layout |

- The two blink entries are inner labels of the steps, so they are in
  `src/game/hooks.txt` (the override check is emitted there). Every jump to
  0x252DE9 in 0x252D66 first clears +0x0E (0x252DBC, 0x252DCF, 0x252DD9), so
  "redraw now" and "timer is 0" are the same there (the "forced redraw ignored"
  mutation is equivalent; 0x252E81's jump at 0x252EEC was not read; likely the
  same).
- ROM quirk (kept): the blink redraw draws "chosen/owned" (0x2529E7, 5 tiles at
  0x1A0 + 5 * row) also in the trade machine modes 7/8, whose page shows the
  2-tile copies count from the same tiles. Not seen on screen (no script reaches
  modes 7/8: the CHANGER list in bot_trade shows "0/ 2" counts, frames viewed).
- Other descriptors 0x250343 copies (method: dumping the bytes): 0x247FA8
  glossary 2 x 7 from (24, 32), step 7 x 2 (set up at 0x247E29); 0x247996 name
  entry grid 17 x 4 from (8, 40), step 1 x 2; 0x2479A0 its page line 3 x 1 from
  (8, 96), step 6. They keep the ROM's bytes (see "Still fixed").

### Layout fields added (`layout_cards.*`, constraints in `layout.cpp`)

| Key | ROM | Range | ROM source |
|---|---|---|---|
| `card_shop.kind.x` | 2 | 0-19 | record 0x252D58 |
| `card_shop.name.x` | 3 | 0-19 | record 0x252D2E |
| `card_shop.name.tiles` | 8 | 1-12 | 0x2522AD (H = 8), fill 0x252C78 (H = 0x28); 5 rows x 12 = 60 of the 64 tiles 0x160-0x19F below the counts, so the counts never move |
| `card_shop.count.x` | 13 | 0-15 | record 0x252D3C |
| `card_shop.copies.x` | 16 | 0-18 | record 0x252D4A |
| `deck_bar.cursor.x` / `.y` | 2 / 1 | 0-19 / 0-18 | descriptor 0x249CFF +2/+3 (pixels / 8) |
| `deck_bar.cursor.step` | 6 | 1-9 | descriptor 0x249CFF +4 |

Constraints as data (so `check.py` checks them from the schema): the shop name
within 20 columns and disjoint from the count and from the copies count (all
plane 2). In code only (`check_card_fields`): `deck_bar.cursor.x + 2 * step <= 19`.
`tools/l10n/layout_schema.json` regenerated (`cf2-menu-tests --write-schema`);
check.py refuses `card_shop.name.tiles = 12` with the count at 13 ("the name and
the count overlap"), tried on `work/l10n/stress-cards-badshop.json`. Unit test:
`test_card_layout` (cf2-game-tests, 133 checks).

### Screens (frames viewed)

- `trade_list_ja_stress_wide12.png`: bot_trade frame 15,400 (the CHANGER list):
  no pack; stress-cards pack (names cut at 8 tiles: "[lappb häøfku 다"); the
  same with `layout_shop2.json` (12 name tiles, count 15, copies 17): every name
  whole ("[lappb häøfku 다라마]", "[öyäø is 다라마 kts]"), counts "0/ 2" at column 15,
  cursor arrow at column 2 clear of the names. Same frames as the run without
  the layout (the layout keeps the game's timing).
- `shop_x2_ja_stress_wide.png`: frames 11,400 (shop) and 15,400 with
  `layout_shop.json` (name x 2, kind x 1): names longer, but the cursor arrow
  (fixed at column 2) covers a name's first tile (frame 15,400 row 2): hence the
  docs/l10n.md advice to keep the name at 3 or more.
- `deck_bar_rom_vs_step5.png`: `work/lay7/cards_bar.txt` (cards_screens'
  steps to the button bar, then RIGHT, RIGHT; not committed), text 51 =
  `{col:0}Okay{col:5}Quit{col:10}Undo`: with the ROM's step 6 the cursor lands
  on "Quit"'s Q and "Undo"'s o (top); with `deck_bar.cursor.step` 5 it stands
  one column left of each word (bottom). Frames 4,300 / 4,420 / 4,495.
- Seen in the same frames: the right page arrow sits at column 19 of the first
  row, next to a count at 15-19.

### Verification (wave 7)

| Check | Result |
|---|---|
| cf2-fntest `--routines list` bot_shop (100,060 frames) | all entries match: shop_page 1, shop_blink 120, shop_blink_redraw 11 |
| cf2-fntest `--routines list` bot_trade, first 20,000 frames | all entries match: shop_page 2, shop_blink 288, shop_blink_redraw 26 |
| cf2-fntest `--routines cursor` (cursor,list for deck_save/cards_screens) | all entries match: cursor.setup deck_save 26, cards_screens 16, glossary_options 70, name_entry_deck 9, name_entry_rom 3, reload 10; list.page 8 / 3, count_step 84 / 364 (deck_save / cards_screens); story_duel 7, bot_trade (first 20,000 frames) 241 |
| cf2-gamecheck `--game all --poison`, no pack | same game, 0 differing ticks, busy VBlanks equal, save flash the same (final build, `work/lay7/v3`): story_duel 47,353, deck_save 51,027, reload 3,259, cards_screens 7,429, glossary_options 10,286, name_entry_deck 3,855, name_entry_rom 2,390; bot_shop 100,053 (first build, `work/lay7/v1`) |
| cf2-gamecheck bot_trade first 20,000 frames | 1 differing tick (19,327: RAM 0x6F82 0 vs 1); the same single difference with the three new routines left out (`--game` = every routine but list.shop_*, `work/lay7/v1/gc_bot_trade20k_base.log`), so not from this work; shop_page 2, shop_blink 288, redraw 18 game-level calls |
| cf2-verify story_duel, no overrides | LOCKSTEP OK, 47,400 frames |
| ctest | 46/46 work/build-lay7, 46/46 work/build-lay7-recomp |

- bot_shop's game-level run has 0 calls of the shop routines: cf2-gamecheck pins
  six reads, the bot's duels go differently and its presses stop reaching the
  shop. The game-level check of the shop is bot_trade's.
- Per-routine numbers (cf2-fntest): list.shop_page ROM 40,045 / 36,221
  states per entry (bot_shop / bot_trade), charged 37,452 / 36,812;
  list.shop_blink 139.3 / 96.3 vs 112.6 / 76.7; list.shop_blink_redraw 2,793 /
  3,005 vs 2,412 / 2,616; cursor.setup 66 vs 66 (after setting the charge from
  the first run's 84).

### Mutation check (wave 7)

`tools/game/mutate.py --muts tools/game/mutations_lay7.txt` (MUT_TREE
`work/lay7/mut/tree`, MUT_BUILD `work/build-lay7-mut`; mutate.py now runs a bot
script from its `# save:` header and takes `SCRIPT@N` for the first N frames).
Results: `work/lay7/mut1.log`, `mut2.log`.

| Mutation | Result |
|---|---|
| shop: rows per page for set-up, 5 rows, count tiles cleared, kind map entry, blink count cell, blink phase | caught (bot_trade@12000) |
| shop: forced redraw ignored | missed: equivalent (above) |
| shop: blink blank count stride | missed on bot_trade@12000 (the blank phase came only with the cursor on row 0, where the stride does not matter); caught on bot_trade@17000 (the CHANGER list, cursor on row 1) |
| cursor: deck bar step | caught (cards_screens) |
| cursor: step y, XIX past the descriptor | caught (glossary_options) |

Total: 11 run, 10 caught, 1 equivalent (no unexplained miss).

### Still fixed (not done in this wave)

1. Card data panel 0x24256B-0x2429A0 (about 260 instructions, 3 paths: a
   character card, the duel's stats record at QIX (0x242819), AC/RE
   (0x242768); 10 callers with panel tiles IX = 0x60, 0x100, 0x1D0, 0x128,
   0x190, 0xF0). Its name is 7 tiles (0x24261D H = 7) in row 0 of a 7 x 3
   block (21 tiles from IX, cleared at 0x24258D) put at (x + 1, y + 8) by
   0x200A31 (BC = 0x0307); rows 1-2 hold the kind icon (IX + 7), the BP label
   and digits (IX + 8..13) and SP (IX + 14..20). A wider name needs tiles past
   IX + 20 (the gap to the picture tiles IY is 3 tiles for the callers with IX
   = 0x1D0) and map cells beside the 7-column block under the picture: neither
   checked. Not rewritten.
2. Duel hand list box: the names (3-10) already reach the card picture at
   column 11 (frames of wave 6), so the box cannot widen on that screen;
   `hand.*` keeps its limits.
3. `card_list.top` and the cursor bar / sort label rows: the list cursor rows
   come from the generic cursor task 0x250E7E and the sort label from the ROM
   tail 0x2534AF; not rewritten.
4. The generic cursor movement (0x250636, 0x251064-0x25110F) is still ROM, so
   the name entry grid stays 4 x 17 and names.* is unchanged. The glossary
   (0x247FA8) and the text 41/44 cursors are not fields: their text columns are
   the `column_lists()` the loader (l10n.cpp, not owned here) splits the
   translation into, and a cursor field without them would misplace the text.
5. Page arrows 0x253323 / 0x25335A only draw the arrow pictures (0x206B30 with
   WA = 0x0601 / 0x0101) into tiles 0xF0 / 0xF1, or blank them; where those
   tiles show is set by the screen's map, not here, so there is no position to
   make a field of. Tab switching (step 0x24910A): not read.
6. The pages 0x2526F3, 0x252856, 0x252B85, 0x252F27 and the step 0x252799
   (unreached by every script) keep the 8-tile names.

### Edits to shared files (wave 7, layouts)

- `src/game/routines.h` (one declaration `cursor_routines()`),
  `src/game/routines.cpp` (`&cursor_routines()` in `all_routines()`).
- `src/recomp/recomp.cmake`: one `target_sources` line for `cursor.cpp`,
  `routines_cursor.cpp`.
- `src/game/hooks.txt`: 252DE3, 252DE9.
- `src/apps/cf2-fntest/game_tests.cpp`: shop field checks in `test_card_layout`.
- Not edited: `CMakeLists.txt`, `src/apps/cf2-fntest/main.cpp`.
- Owned files changed: `src/game/screens.{h,cpp}`, `routines_screens.cpp`,
  `layout.cpp`, `layout_cards.{h,cpp}`, `tools/game/mutate.py` (bot saves,
  `SCRIPT@N`), `tools/l10n/layout_schema.json` (regenerated), docs/l10n.md
  (Layout); new: `src/game/cursor.{h,cpp}`, `routines_cursor.cpp`,
  `tools/game/mutations_lay7.txt`.
- The builds and checks above ran on the shared working tree, which also held
  the other wave 7 workers' uncommitted edits (bot, done test) at the time.

## 2026-11-23 (wave 8: layouts worker)

Goal: the layouts still fixed in ROM code become pack-controllable (ROM value as default),
register-exact with the ROM's layout. Build dirs `work/build-lay8` (ROM-less; final code in
`work/build-lay8/final`) and `work/build-lay8-recomp` (CF2_ROM; final code in
`work/build-lay8-recomp/final`); logs under `work/lay8/`, screenshots under
`work/l10n/shots/wave8/layouts/`. Done: item 1 (cursor movement, wider name grid, the three
column lists' cursors), item 3 (hand list second row), item 5 (the cursor arrow of every card
list, the gift list page and step). Not done: item 2 (card data panel) and item 4
(`card_list.top`): "Still fixed" below.

### The grid cursor (`src/game/cursor.*`, shims `routines_cursor.cpp`)

Method: disassembly of 0x250343-0x2508AA and 0x250E7E-0x251126 (`work/lay8/d_cursor.txt`),
the callers' `lda XIX,<descriptor>` before `call 0x250343` (bytes dumped from the ROM), and
`ngpc-run --trace` of bot_trade frames 15,270-15,300 for the card lists' cursor. Confidence:
confirmed by both checks unless marked.

| Routine | Address | What it does |
|---|---|---|
| cursor.setup | 0x250343 | (wave 7) the 8-byte descriptor into the cursor record; now also takes the column lists' columns, the card lists' arrow column and the pack's name grid width from the layout |
| cursor.move | 0x25100B | UP/DOWN over the rows (+0x53; wrap when +0x58 bit 1), else LEFT/RIGHT over the columns (+0x52; wrap when bit 0) -> carry |
| cursor.move_rows / move_cols | 0x25108A / 0x25106E | A = items, W = 0xFF wraps; C (+-1) from 0x2008A7 / 0x2008C5 moves +0x51 / +0x50; LEFT/RIGHT only when the held bits (0x4FDA & 0x0F) equal the repeat bits (0x4FDD: no diagonal); E = 0xFF at an edge or with A <= 1 (then nothing moves and no sound); a move sounds 0x4005 and sets +0x5C = 0x10 |
| cursor.item | 0x251064 | A = +0x51 * +0x52 + +0x50 (W = the product's high byte) |
| cursor.sprite_x / _div | 0x2510CF / 0x2510E3 | +0x12 = column * step x * 8 + x (signed byte); _div adds column / +0x59 items when +0x59 > 1 |
| cursor.sprite_y / _div | 0x2510FB / 0x25110F | +0x16 = row * step y * 8 + y (unsigned); _div adds row / +0x5A (signed row) |
| cursor.pad_or_move | 0x2507F5 | (XIY) = 1 on A, 2 on B (sounds 0x600A + 0x400A / 0x4006, carry); else UP/DOWN without wrap, LEFT/RIGHT with wrap, E = 0 after the horizontal |
| cursor.name_grid | 0x250636 | the name entry grid's step (task 0x250613): A reports (+0x55); with the editor's name at its last byte the next step is 0x250674 (ROM: to END); UP/DOWN off the grid hands the cursor to the page line task (+0x5E) at item column / 6 (row 0, or the line's last row going up); OPTION: the line's item 2 (END) |
| cursor.name_line | 0x250748 | the page line's step (task 0x250725): UP/DOWN off the line back to the grid at item * 6 + grid column % 6 (at most its last column), row 0 or its last row; OPTION: item 2 |

- Descriptors (cols x rows, item 0 at (x, y) pixels, step): 0x247996 name grid 17 x 4 (8, 40)
  1, 2; 0x2479A0 page line 3 x 1 (8, 96) 6; 0x247FA8 glossary 2 x 7 (24, 32) 7, 2;
  0x24903B CARD MENU (text 41) 2 x 2 (8, 120) 10, 2; 0x24904B build choice (text 44) 2 x 2
  (16, 120) 10, 2; 0x249CFF deck bar 3 x 1 (16, 8) 6; 0x249B87 the list screens' tab row 4 x 1
  (0, 16) 4; 0x249B8F the card lists' arrow 1 x 8 (8, 24) 1, 2 (set up by 0x24993E, which
  every list screen calls: deck building, album, gift, shop, trade machine); 0x24B325 the same
  arrow for 0x24B2A5 (callers 0x24E857-0x24ED15); 0x24B31D 1 x 8 (8, 16). Others not used:
  0x248335 2 x 8, 0x249043, 0x24A0FD, 0x24B315, 0x24B692, 0x24B97E.
- Correction to wave 7 ("Still fixed" 4, and "the shop list's cursor arrow"): the shop's arrow
  is not 0x24B325 but the shared 0x249B8F (trace above), so one field moves the arrow of every
  card list. Confidence: confirmed (trace; the CHANGER frame with the field changed, viewed).
- The page line's 6-column split (`col / 6`, `item * 6`) is in the code, not the descriptor;
  with a pack grid wider than 17 the column / 6 can pass the line's last item (columns 18, 19
  -> 3), so the readable code clamps it to the line's last item (ROM: never reached, columns
  stop at 16). Confidence: confirmed (code); the 19-column frames viewed.

### Layout fields added (wave 8)

| Key | ROM | Range | Used by | ROM source |
|---|---|---|---|---|
| `glossary.col0` / `.col1` | 0 / 7 | 0-10 / 2-12 | cursor.setup (x = 24 + 8 col0, step col1 - col0), the loader's column split | descriptor 0x247FA8 |
| `card_menu.col0` / `.col1` | 1 / 11 | 1-15 / 3-17 | the same (x = 8 col0) | descriptor 0x24903B, text 41 |
| `build_choice.col0` / `.col1` | 2 / 12 | 1-15 / 3-17 | the same | descriptor 0x24904B, text 44 |
| `card_list.cursor.x` | 1 | 0-19 | cursor.setup (x = 8 col) | descriptors 0x249B8F, 0x24B325 |
| `hand.name.rows` | 1 | 1-2 | cards.hand_list | (new: the free map row under each name) |
| name entry pack rows of 18-19 cells | 17 | 17-19 | cursor.setup (cols), names::draw_grid | descriptor 0x247996 |

Constraints as data (check.py checks them from the schema): each list's col1 at least col0 +
2; the arrow column disjoint from the deck list's name and kind icon, the shop's name and kind
icon and the album's number (pairwise: a name and a kind icon may share columns, other planes).
In code (`check_card_fields`): `hand.name.rows` 2 needs `hand.top` <= 9.
`layout::ColumnList` gained `col_key`; `layout::on_table()` gives a list's columns from a
table; `l10n.cpp` splits a translation at the pack's columns (`columnize(toks,
on_table(*cl, m_layout))`), and `menu_layout.column_list(values=)` does the same for check.py.
`tools/l10n/layout_schema.json` regenerated (`column_lists` carry `col_keys`).

- Wide name grid: `name_entry::Pack::cols()` = 17 or the longest row (at most 19);
  `cell()` indexes row * cols. Columns 17-18 go into tiles 0xDC + 2 row + k (unused on the
  screen: `tools/game/tiles_used.py` over name_entry_rom frames 720-2,000; the ROM page uses
  0x98-0xDB, the label line 0xF0-0xFF) and on plane 1 at (1 + column, 4 + 2 row), beside the
  ROM's 17 x 4 block. More rows: no (the grid rows are map rows 4, 6, 8, 10 and the page line
  is row 12). Confidence: confirmed (frames viewed).
- Hand list second row (decision for item 3): the picture cannot move (card data panel), so
  a wider box is impossible; of reflow, scroll, abbreviation key and second row, the second row
  is the simplest correct one: each entry is two map rows high (the icons) and the row under
  each name is empty (map dump of story_duel frame 5,300: rows 4, 6, 8, 10 cols 3-10 are 0).
  With `hand.name.rows` 2 the name is laid out in 2 rows of `hand.name.tiles` in 16 scratch
  tiles 0x130-0x13F (word wrap through `text::draw_text` for a translated name, `draw_plain`
  for a ROM name), copied to the row tiles 0x60 + n row and 0x100 + n row (0x100-0x127 unused
  while the list shows: tiles_used over story_duel's 12 hand list frames). Scrolling was
  rejected (a timer and redraws the game does not have), an abbreviation key needs a second
  string per card. Confidence: confirmed (frames viewed).

### The card gift list (`screens.cpp`, routines `list.gift_*`)

The pages left by wave 7: coverage of the bot scripts that finished (`work/lay8/cov/`:
bot_fresh_grind, bot_trade7) reaches none of 0x2526F3, 0x252856, 0x252B85, 0x252F27,
0x252799. Exploring DECK WORK by hand (`work/lay8/give_lists.txt`, frames viewed) found
0x2526F3: DECK WORK -> カードをあげる -> CARD CHOICE (choosing up to 6 kinds of card to give;
no link cable is needed to choose them). New script `tests/inputs/card_gift` reaches the page
(2 entries) and its count step (992 entries) and 0x252A7D (the 6-kind check).

| Routine | Address | What it does |
|---|---|---|
| list.gift_page | 0x2526F3 | as the deck list page (0x251E76) but the set-up 0x2529B1 with E = 8 (`div` page count, clamp) instead of 0x252233, and the count cell 0x2529E7; the deck list's map records 0x251F28 / 0x251F36 / 0x251F1A, so `card_list.*` lays it out (names up to 16 tiles, counts moved at > 8) |
| list.gift_step | 0x252799 | B: redraw the row; A: the count kept at +0x51; LEFT/RIGHT: C = +-1 on 0x510E + card when 0x252A7D allows (A = 0xFF: a 7th kind), refused below 0 or above the copies owned (0x64F6, whole byte); sound 0x4005, 0x252A3B (kinds chosen -> +0x52, 6 - that at tile 0x1F0) and record 0x24B2E1; the row blinks as in 0x251F44 |
| list.chosen_count_cell | 0x2529E7 | "chosen/owned" (0x510E / 0x64F6 + card, unmasked) in 5 tiles at `tiles` + 5 row (the shop's too) |

- 0x252856 (6 rows of a deck's cards: 0x510E, cells 0x2523B8 / 0x252AB1 / 0x252AEF, records
  0x2528F5-0x252911; callers 0x24AF10, 0x24AFF3) and 0x252B85 (8 rows, records 0x251F28 /
  0x252618 / 0x251F1A; callers 0x24B402, 0x24B42A) and 0x252F27: still not reached by any
  script and not rewritten (other cells, not a copy of the gift page). Guess: they belong to
  the receiving side of the card trade (needs a link partner) and the deck view.

### Screens (frames viewed, `work/l10n/shots/wave8/layouts/`)

- `name_entry_grid_19cols.png`: a Latin pack with 19-cell rows (`work/lay8/names-wide.json`,
  script `work/lay8/wide_grid.txt`): row 0 `A`-`S` in 19 columns, the cursor on S (column 18),
  "AS" typed, down off the grid and back, the cursor on END from column 18.
- `columns_glossary_cardmenu.png`, `build_choice_rom_vs_1_9.png`: the stress pack with ROM
  columns (top) and with `glossary.col0/1` 1/8, `card_menu.col0/1` 2/10, `build_choice.col0/1`
  1/9 (bottom): entries and the cursor move together (glossary frames 1,400 / 2,800,
  CARD MENU 1,600 / 1,650 of cards_screens, build choice 8,430-8,540 of glossary_options).
- `list_cursor_rom_vs_0.png`: CHANGER list (bot_trade frame 15,400) ROM / `card_list.cursor.x`
  0 with `card_shop.kind.x` 1, `card_shop.name.x` 2, 10 name tiles: the arrow at column 0, the
  names one column left; the deck list and the album with the same layout (`layout_cols.json`).
- `hand_list_rows1_vs_rows2.png`: story_duel frames 5,300 / 7,210 with the stress pack,
  `hand.name.rows` 1 (names cut at 8) and 2 (e.g. "[öyäø is 다라마" / "kts]"); the field and
  battle screens after it unchanged.

### Verification (wave 8)

| Check | Result |
|---|---|
| ctest | 47/47 `work/build-lay8/final` and 47/47 `work/build-lay8-recomp/final` (final code) |
| cf2-verify story_duel, no overrides (final code) | LOCKSTEP OK, 47,400 frames |
| cf2-gamecheck `--game all --poison`, no pack, final code (`work/lay8/v5`) | same game, 0 differing ticks: story_duel 47,353, reload 3,259, deck_save 51,027, glossary_options 10,286, name_entry_rom 2,390, name_entry_deck 3,855, name_entry_cursor 2,303, cards_screens 7,429, card_gift 5,241; bot_trade7 the same single 0x6F82 tick as below (game-level calls there: cursor.setup 33, shop_page 10, shop_blink 2,182, chosen_count_cell 3) |
| cf2-fntest `--routines cursor,list,cards,names,text.draw_text`, final code (`work/lay8/v6`) | all entries match: story_duel, name_entry_rom, reload (with the synthetic cases), glossary_options, name_entry_deck, name_entry_cursor, cards_screens, card_gift (gift_page 2, gift_step 992, chosen_count_cell 35; charged 34,213 / 319.2 / 1,920 vs ROM 33,821 / 316.5 / 1,922 states per entry); bot_trade7 (cursor.setup 36, move 12,225, sprite_x 28,041, shop_page 11, shop_blink 1,644, chosen_count_cell 175) and bot_trade's first 20,000 frames (cursor.setup 241, move 10,095, chosen_count_cell 34) |
| cf2-gamecheck, long bot scripts (`work/lay8/v3`) | same game, 0 differing ticks: bot_grind 569,054, bot_story 300,053 (bot_opp12, bot_trade still running at the report: `work/lay8/v3/gc_bot_opp12.log`, `gc_bot_trade.log`) |
| cf2-gamecheck `--game all --poison`, no pack (`work/lay8/v3`, code of 17:16) | same game, 0 differing ticks, busy VBlanks equal: story_duel 47,353, reload 3,259, deck_save 51,027, glossary_options 10,286, name_entry_rom 2,390, name_entry_deck 3,855, cards_screens 7,429, card_gift 5,241, capcom_duel 47,513, tutorial 8,923, world_map 15,788, story_duel2 41,211, free_battle_win 39,915, bot_zett 44,750, bot_shop 100,053, bot_place8 44,055, bot_vanguard 94,055, bot_rooftop 135,653, bot_fresh_grind 163,053 |
| the same, bot_trade7 | 1 differing tick (24,509: RAM 0x6F82 0 vs 1, the BIOS joypad copy); the same single difference with the cursor and list groups left out (`gc_bot_trade7_base.log`), so not from this work (the checker's input-timing artifact, docs/findings.md) |
| cf2-fntest every routine (`work/lay8/v4`) | 0 failures but the known `task.run_list` BIOS/flash entries (1-8 per script) on the 19 scripts listed above but bot_fresh_grind |
| cf2-fntest `--synthetic` on reload (`cursor,text.draw_text`) | 1,792 cases per movement routine (grid sizes 1 x 1 to 19 x 4, positions at and past the edges, all 16 pad states with held != repeat, modes 0/1/2/0x13, origins above 127, divisors 0-3): 0 failed |

Per routine (cf2-fntest, final code, `work/lay8/v6`: entries summed over story_duel,
name_entry_rom, reload, glossary_options, name_entry_deck, name_entry_cursor, cards_screens,
card_gift; states per entry averaged over them):

| Routine | Address | Captured entries | Failed | Synthetic | ROM states/entry | Charged/entry | Game level (bot_trade7, cf2-gamecheck) |
|---|---|---|---|---|---|---|---|
| cursor.setup | 0x250343 | 408 | 0 | - | 66.0 | 66.0 | 33 |
| cursor.move | 0x25100B | 41,907 | 0 | 1,792 (0 failed) | 186.0 | 186.3 | called |
| cursor.move_rows | 0x25108A | 46,122 | 0 | 1,792 (0 failed) | 67.0 | 67.4 | called |
| cursor.move_cols | 0x25106E | 44,501 | 0 | 1,792 (0 failed) | 54.1 | 54.9 | called |
| cursor.item | 0x251064 | 40,529 | 0 | 1,792 (0 failed) | 33.0 | 33.0 | called |
| cursor.sprite_x | 0x2510CF | 68,301 | 0 | 1,792 (0 failed) | 46.0 | 46.0 | called |
| cursor.sprite_x_div | 0x2510E3 | 4,274 | 0 | 1,792 (0 failed) | 57.0 | 57.0 | - |
| cursor.sprite_y | 0x2510FB | 72,584 | 0 | 1,792 (0 failed) | 46.0 | 46.0 | called |
| cursor.sprite_y_div | 0x25110F | 4,274 | 0 | 1,792 (0 failed) | 57.0 | 57.0 | - |
| cursor.pad_or_move | 0x2507F5 | 4,263 | 0 | - | 219.5 | 209.4 | - |
| cursor.name_grid | 0x250636 | 3,678 | 0 | - | 687.4 | 676.7 | - |
| cursor.name_line | 0x250748 | 964 | 0 | - | 527.8 | 541.7 | - |
| list.gift_page | 0x2526F3 | 2 (card_gift) | 0 | - | 33,821 | 34,213 | - |
| list.gift_step | 0x252799 | 992 (card_gift) | 0 | - | 316.5 | 319.2 | - |
| list.chosen_count_cell | 0x2529E7 | 35 (card_gift) | 0 | - | 1,922 | 1,920 | 3 |
| cards.hand_list | 0x2195C9 | story_duel (and every duel script in v4) | 0 | - | as wave 6 | as wave 6 | - |

### Mutation check (wave 8)

`tools/game/mutate.py --muts tools/game/mutations_lay8.txt` (MUT_TREE `work/lay8/mut/tree`,
MUT_BUILD `work/build-lay8/mut`; logs `work/lay8/mut1.log`, `mut2.log`, `mut3.log`, one run
at a time). The first run used `--routines cursor` on reload, which has no
`text.draw_text` entry to start the synthetic cases from, so four movement mutations were
missed there; rerun with `cursor,text.draw_text` they are caught.

| Mutation | Result |
|---|---|
| first / last item edge, vertical / horizontal wrap bit, item column, divisor 1, pixels per tile, A/B report, B sound, full name to END, line to grid column, item to the screen, glossary / card menu / build choice cursor base | caught (glossary_options, cards_screens, name_entry_rom, name_entry_deck) |
| one-item axis, no wrap, diagonal check, signed x origin | caught (reload, synthetic cases) |
| grid to line column (col / 5) | caught (name_entry_cursor: no older script leaves the grid from column 5+) |
| grid to line row going up | equivalent (the page line has one row) |
| divisor path (signed row) | equivalent on every reachable value (rows below 128) |
| hand: second rows blanked | caught (story_duel) |
| hand: rows test | equivalent (with `hand.name.rows` 1 the general path draws the ROM layout the same) |
| gift: at most the copies owned, kinds left record | caught (card_gift) |
| gift: owned byte masked, page count cell | missed: no owned byte has bit 7 set on the gift screen (the counts show " n/ m" from the whole byte), so the masked and unmasked reads agree on every reachable save (likely equivalent) |
| gift: rows per page for set-up (E = 5) | missed: card_gift's tab has one card, so the page count is 0 with either E (data) |

### Still fixed (wave 8)

1. Card data panel 0x24256B-0x2429A0 (not rewritten). Per caller (IX = panel tiles, IY =
   picture tiles; reached = in a coverage file of the committed scripts):

   | Caller | IX / IY | Screen | Reached | Room for a longer name |
   |---|---|---|---|---|
   | 0x239DC3, 0x239E52 | 0x1D0 / 0x1E8 | duel hand list, picture at columns 11-19 | every duel script | no: the name row (12-18, row 9) has the picture frame at columns 11 and 19 and the box at 0-10; 3 free tiles 0x1E5-0x1E7 (tiles_used over story_duel's hand list frames) but no map cell |
   | 0x239F22, 0x23A007 | 0x1D0 / 0x1E8 | duel field, own card (story_duel 6,237 / 5,182) | yes | no: the field's slots start right of the picture (frame 6,260 viewed) |
   | 0x23A032 | 0x128 / 0x1E8 | battle, the second picture (story_duel 6,506) | yes | no: the two pictures touch (frame 6,530 viewed) |
   | 0x211134 | 0x100 / 0x120 | (story_duel 21,016, bot_trade7 5,276; the panel is not on screen in frames 21,030-21,150 viewed: likely drawn off-screen first) | yes | not checked |
   | 0x24DE14, 0x24DE78 | (from the caller) / 0x140 | card viewer | cards_screens, bot_trade | no: the support panel is right of it at columns 9-19 |
   | 0x20FCA3, 0x211302, 0x24193B, 0x24402D, 0x24404C | 0x60, 0x100, 0x190, 0xF0, 0x1A0 | not reached | no | not checked |

   The two rows under the name hold the kind icon (IX + 7), BP (IX + 8..13) and SP (IX +
   14..20), so the name cannot wrap onto them. The name already goes through the pack's text
   path (0x206651 readable), so a proportional font fits more letters into its 7 tiles.
   A readable rewrite (260 instructions, 18 bytes of stack locals, three paths) would make no
   layout possible on any reached caller, so it was left for later.
2. `card_list.top` (range 3-3): the deck building list's 8 rows are map rows 3-17 under the
   title/counts (0-1) and the tab row (2), with the sort label or the BP/SP bar in row 18; no
   row is free to move to. The cursor arrow's rows (descriptor y 24, step 2) and the sort label
   (ROM tail 0x2534AF) stay where they are.
3. Pages 0x252856, 0x252B85, 0x252F27: not reached by any script and different cells from
   the gift page; they keep 8-tile names (not rewritten).
4. The name grid's rows: 4 at most (the page line is map row 12).
5. Page arrows 0x253323 / 0x25335A: draw into tiles 0xF0 / 0xF1 only (wave 7, item 5).

### Edits to shared files (wave 8, layouts)

- `src/apps/cf2-fntest/main.cpp`: synthetic cases for the eight cursor movement helpers
  (sizes, positions, pad states, wrap modes, origins, divisors).
- `src/apps/cf2-menu-tests/main.cpp` (`constraints` suite's reference): the arrow column
  (ROM 1) against the deck list's name and kind icon and the album's number.
- Not edited: `src/game/routines.{h,cpp}` (the new routines are in `cursor_routines()` and
  `screen_routines()`), `src/recomp/recomp.cmake`, `src/game/hooks.txt`, `CMakeLists.txt`.
- Owned files changed: `src/game/cursor.{h,cpp}`, `routines_cursor.cpp`, `layout.{h,cpp}`,
  `layout_cards.{h,cpp}`, `screens.{h,cpp}`, `routines_screens.cpp`, `card_screens.cpp`,
  `names.{h,cpp}`, `name_entry.{h,cpp}` (minimal: `cols()`, rows up to 19), `l10n.cpp` (the
  column split only), `tools/l10n/check.py`, `menu_layout.py`, `layout_schema.json`
  (regenerated), `tools/game/verify_all.sh` (saves for the new scripts),
  `tests/test_name_entry.cpp`, docs/l10n.md (Layout, Name entry pages); new:
  `tools/game/mutations_lay8.txt`, `tests/inputs/card_gift.{steps,txt}`,
  `tests/inputs/name_entry_cursor.{steps,txt}` (and their rows in tests/inputs/README.md).
