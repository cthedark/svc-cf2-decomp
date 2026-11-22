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
