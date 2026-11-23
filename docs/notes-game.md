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
