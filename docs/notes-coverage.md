# Coverage and oracle notes (Phase 2 coverage, Phase 1 verification depth)

A dated evidence log. Each claim names the method and a confidence: **confirmed**
(checked against the game or the oracle), **likely** (several sources agree),
**guess** (chosen, not checked). Corrections go below the original entry; nothing
is deleted. Addresses are CPU addresses. Frame numbers are ngpc-run's, 1-based
unless marked as input frames (0-based, as in `tests/inputs/*.txt`).

## 2026-11-21

### Tools added

| Tool | What it does |
|---|---|
| `ngpc-run --coverage PATH` | Writes every executed instruction start (ROM, RAM, BIOS stubs) with its length, the function it ran in and the first frame, and every control-transfer target (call, computed call, jump, computed jump, interrupt handler) with first frame, count and source. Recorder: `src/ngpc/coverage.{h,cpp}`, fed from the existing CPU trace hook; `src/cpu/` is unchanged. |
| `ngpc-run --oracle-dump DIR` | At each VBlank start (line 151 drawn, before the BIOS pad copy, which is where Mednafen ends a frame): work RAM 0x4000-0x6FFF to `ram.bin`, an FNV-1a hash of the picture to `video.txt`, optional raw pictures (`--rgb-every`, `--rgb-from/--rgb-to`), the game's frame counter and pad to `tickpad.txt`, and cart 0x3F8000-0x3FFFFF to `flash.bin` at the end. |
| `ngpc-run --pin-reads PC,...` | Reads of 0x8008/0x8009 (raster position) and 0x91-0x97 (RTC) by instructions at those addresses return 0. For oracle runs only. |
| `ngpc-run --psg-gain G --dac-gain G` | Mix levels (defaults below). |
| `tools/coverage_diff.py` | Unions coverage files, compares them with `config/functions.txt` (optionally Ghidra function bodies and instruction index), writes `config/runtime_functions.txt`. |
| `tests/inputs/*.steps`, `mkscript.py` | Input scripts (see `tests/inputs/README.md`). |
| `work/oracle/apply_cvs_hooks.py`, `run_cvs.sh` | Local-only hooks in the Mednafen 1.32.1 NGP module (never linked or shipped): input from our script format, or keyed to the game's frame counter (`CVS_TICKPAD`); the same dumps as `--oracle-dump`; pinned reads (`CVS_PIN_PCS`); a fixed RTC start (`CVS_RTC=1`) or an RTC that follows ngpc-run's time at the same game tick (`CVS_RTC=2`); unthrottled headless runs, exit after N frames. |
| `work/tools/cmp_oracle.py`, `tick_stats.py`, `sbs.py` | Compare two dump directories frame by frame or by game tick; side-by-side pictures. |

Mednafen has no command-line movie playback and no headless RAM dump (its
debugger was not built). Driving it through its own movie format would need its
hotkeys, which a headless SDL dummy driver cannot send. So the hooks above were
added to the local build instead. Method: reading Mednafen's `src/drivers/main.cpp`
and `src/ngp/neopop.cpp`. Confidence: confirmed (the hooked build reproduces the
title frames already shown to match).

Coverage recorder rules (unit tests `coverage`, `coverage_repeat` in
`tests/test_coverage.cpp`): a transfer is classified by the previous instruction
(MAME disassembly text: `call`/`calr`, `jp`/`jr`/`jrl`/`djnz`, `ret`/`retd`, `reti`,
`swi`); entering the HLE BIOS stubs at 0xFF1200-0xFF15FF without a branch is an
interrupt or SWI, and its context is kept until the matching `reti`, so a call
interrupted right after it still counts as a call; an instruction at the same pc
again (`ldir`, `ldirw`) is a repeat, not a transfer; a stub at 0xFF1300-0xFF1347
jumping out reaches an interrupt handler. Over the three scripts no transfer was
left unexplained (`# unexplained transfers: 0` in each coverage file).
Confidence: confirmed (counts).

### Input scripts

`story_duel` (new game through the first duel to the main menu, about 47,300
frames), `deck_save` (adds deck building, card album and the SAVE menu, about
51,000), `reload` (CONTINUE from that save, battle menu, glossary, town map, about
3,200). Frame tables in `tests/inputs/README.md`. Method: viewing PNG frames
(`ngpc-run --png-every`). Confidence: confirmed for the screens listed there.

- The first duel is played by a generic turn cycle (back out with B, play the first
  card, attack, end turn), not by a fixed sequence, because the card draws change
  whenever CPU timing changes (next section). The way back to the main menu goes
  through the town map's OPTION MENU. The same script reaches the same main menu
  with and without `--pin-reads` (frames 47,120-47,340 viewed in both). Confirmed.
- BACK TO MAIN MENU on the town map asks "save?" first; "no" stays in the menu.
  So `story_duel` also saves. Confirmed (frames 46,560-47,240).
- The saved record loads: `reload` shows CONTINUE on the title, and the DATA SAVE
  screen shows the record's CPU 0 won / 1 lost and album 30/424. Confirmed.

### Game facts found on the way

- **0x4FFC/0x4FFD is the random number state.** Seeded at boot by
  `ld (0x4ffc),(0x8008)` / `ld (0x4ffd),(0x8009)` at 0x20293F/0x202945 (raster
  position) and stirred by 0x2006D4 (adds `(0x8008)` at 0x2006E3 and the RTC
  seconds `(0x96)` at 0x2006E7) and 0x200700 (adds the frame counter 0x4FFA,
  `(0x8008)` at 0x200712 and `(0x8009)` at 0x200716), then looks up a table at
  0x262400. These six instructions are the only reads of 0x8008, of 0x96 and, apart
  from raster waits at 0x2000F2/0x2071DA/0x20757A, of 0x8009 in the code area.
  Method: byte search of 0x200000-0x26FFFF for the operand encodings, then
  disassembly. Confidence: confirmed for the reads; "random number state" likely
  (pinning the six reads makes both emulators deal the same cards).
- 0x4FFA (word) is the main loop's frame counter, 0x4FCB the "loop finished" flag
  (0xFF while the loop waits for VBlank). In every script the counter advances on
  all but 9 of 51,040 frames, so game logic runs at 60 Hz in these screens, not the
  30 Hz the VBlank handler alternation suggested (`docs/notes-disassembly.md`).
  Method: `ram.bin` of the `deck_save` run. Confidence: confirmed for these
  screens.
- 0x4FED is set to 0xFF by the boot VBlank handler 0x20028E (0x2002C3) and cleared
  at its end (0x200346): a "VBlank handler busy" flag. Method: disassembly.
  Confidence: confirmed.
- The title jingle is DAC sample playback: a timer-2 handler at 0x25655F (installed
  at 0x2564F3) streams bytes from a pointer at 0x6E8C with a count at 0x6E90 to the
  DACs, at timer 2 = T1 x 6 (8 kHz). The Z80/PSG plays nothing in it. Method:
  `--reg-trace`, disassembly, and mixing runs with `--dac-gain 0` / `--psg-gain 0`.
  Confidence: confirmed.
- 0x200F3A-0x200F50 is a byte-code interpreter: it reads an opcode from `(XIY+)`,
  indexes a table of 32-bit handler addresses at 0x200F5E and calls it
  (`call T,XIX` at 0x200F4A). Its handlers (0x2010D2, 0x2012D6, 0x201322,
  0x2013CE, ...) are undecoded in Ghidra. Method: coverage + disassembly.
  Confidence: confirmed for the dispatch; the purpose (display scripts?) is a guess.
- The dialogue box gradient is a palette change every 2 lines by micro-DMA channel
  0, started by timer 0 (TI0 = HBlank, TREG0 = 2) and set up per band by a chain
  of timer-1 handlers 0x207240-0x20734A that each reprogram the next (`ld (0x7c),0x10`,
  `ld (0x6fd8),next`). Method: `--trace` of frame 1501. Confidence: confirmed.

### Coverage

Method: `tools/game/run_cov.sh` (the three scripts with `--coverage`, then
`tools/coverage_diff.py` with Ghidra's function bodies, dumped read-only from a copy
of the project by `work/cov/ghidra/DumpBodies.java`, and `work/ghidra/out/instr_index.txt`).
Confidence: confirmed as measurements; they cover what these scripts reach only.

- 31,548 instruction starts executed in cartridge ROM (95,246 bytes), all in
  0x200000-0x25FFFF and the island 0x26E822-0x26EE02. 17 in RAM, all in the
  0x6E00 flash routine.
- **Known ROM functions reached: 1,294 of 3,589 (36.1%)**: FUN 785/1,575,
  cont 457/1,782, tbl 32/141, thunk 10/43, int 8/17, caseD 0/29 (by script:
  story_duel 32.2%, deck_save 35.4%, reload 12.6%).
- **Ghidra-decoded ROM instruction bytes executed: 91,370 of 286,688 (31.9%).**
- 1,266 executed instruction starts are not Ghidra instructions: 1,262 in bytes
  Ghidra left undefined and 4 (0x23B526, 0x23B52A, 0x23B52E, 0x23B533) inside
  instructions Ghidra decoded at a different alignment.
- 2,670 executed instructions in 119 runs lie outside every Ghidra function body
  (`work/cov/outside.txt`), for example 0x2019A9-0x201B2E (one 141-instruction
  routine entered at 0x2019B2), 0x207240-0x20735B (the gradient handler chain) and
  0x20D5F9-0x20E2E0 (12 runs reached from 0x20D4CF).
- **345 runtime-only code entry points** in `config/runtime_functions.txt` (call or
  interrupt-handler targets that are not entries in `config/functions.txt`): 229 inside
  a Ghidra function body (mid-function entries; 290 of all 345 are task
  continuations called from the task walker at 0x200180), 73 where Ghidra decoded
  nothing, 43 outside every body. 13 are interrupt handlers Ghidra missed because
  the game installs them through computed stores: the timer-1 chain
  0x207240-0x20734A (11) and 0x244499/0x2444C7.
- 2,295 known functions were never reached (`work/cov/unreached.txt`), including
  all 29 `caseD_*`; most of the link-cable code 0x253800-0x2563FF is among them.

### Oracle comparison (Mednafen 1.32.1, hooked local build)

All runs: our `--oracle-dump` against `work/oracle/run_cvs.sh` with Mednafen set to
Japanese and the RTC fixed to our start time. Ignored everywhere: 0x6B00-0x6BFF (dead
stack below SP; Mednafen leaves deeper return addresses there) and 0x6C58 (our
deliberate 16 Mbit flash code, `docs/notes-machine.md`).

1. **Frame-keyed input (the script as written), no pinning.** Mednafen's frame n+2
   is our frame n (its 2 startup frames), and its pad for frame j must be script
   frame j-3 (both write the pad at VBlank start; derived from the two frame loops
   and confirmed by the title press at input frame 100 matching).
   - Boot: the random seed differs from frame 3 on: 0x4FFC = 0x20 in ours, 0x28 in
     Mednafen. Ours reads 0x8008 = `raster_hpos`, updated in quarter-line steps and
     counting up (0, 32, 64, 96); Mednafen returns (515 - states into the line) / 4,
     counting down with per-instruction resolution; MAME returns hpos / 4 counting
     up. Method: reading `src/ngpc/k2ge.cpp`, Mednafen `gfx.cpp`, MAME `k1ge.cpp`.
     Confidence: confirmed (values). Which one hardware does: unknown.
   - **First picture divergence: our frame 304.** At our frame 303 Mednafen's main
     loop has not finished its tick (0x4FCB = 0x00, frame counter one behind) after
     NEW GAME was pressed at input frame 300: the work after the press took more
     than one frame of Mednafen CPU time and less than one of ours. From then on the
     two are one frame apart and drift further (Mednafen: 69 frames without a tick in
     51,100; ours: 9 in 51,040). Method: `ram.bin` 0x4FFA/0x4FCB. Confidence:
     confirmed. Cause: CPU timing (Mednafen's TLCS-900 cycle counts, which its own
     source calls wrong, against MAME's); not changed here.
2. **Input keyed to the game's frame counter, random reads pinned.** Our run writes
   the pad per value of 0x4FFA (`tickpad.txt`); Mednafen looks the pad up by its own
   0x4FFA, so both games see the same pad on the same tick; reads at 0x2006E3,
   0x2006E7, 0x200712, 0x200716, 0x20293F, 0x202945 return 0 in both. RAM and
   pictures are compared at the first VBlank start of each tick where the loop is
   idle. Run: `deck_save` (new game, whole first duel, deck work, album, save).
   - **Work RAM is identical at 51,028 of 51,032 compared ticks** apart from the
     items below. The duel, the decks, the album and the menus agree byte for byte.
     Confidence: confirmed.
   - **The saved flash data are identical** (4,626 non-FF bytes in
     0x3F8000-0x3FFFFF) once Mednafen's RTC follows our time at the same tick
     (`CVS_RTC=2`). With a free-running RTC, 11 saved bytes differ by 1 (play time
     and what depends on it: 0x3F8480, 0x3F84D2, 0x3FA088...) and RAM 0x427B/0x42D2
     differ from tick 35,108 on, because Mednafen's extra lag frames put its clock
     about a second ahead at the same tick. Confidence: confirmed (the difference
     goes away with `CVS_RTC=2`).
   - 0x6E8C-0x6E91 (DAC sample pointer and count) differ from tick 13 on. Ours plays
     about 0.64 fewer samples per frame: 3,453 timer-2 handler entries in frames
     14-40 against the 3,469.5 that the timer (768 states per match) produces, while
     Mednafen keeps the exact rate (3,336 samples in frames 15-40, against our
     3,320). So some timer-2 interrupt requests are lost in ours. They are not lost
     to INTET32 writes (one write in that span) or to long masked stretches (none
     longer than 60 instructions in frames 20-21). Method: coverage handler counts,
     `--reg-trace`, `--trace`. Confidence: confirmed (the loss), the cause is
     unknown; it lies in the MCU interrupt/timer code in `src/cpu/`, not changed here.
   - 0x4FED (VBlank busy) is 0xFF in Mednafen at 65 sampled ticks during boot: its
     slower boot VBlank handler is still running at VBlank start. Transient single
     ticks also differ at 0x4189 (tick 3000), 0x6FD8/0x6FD9 (tick 4812, the timer-1
     vector mid-chain) and 0x5007/0x6C27 (tick 49038). Confidence: confirmed; all
     timing, none persists.
   - **Pictures** differ at 26,638 of 51,032 compared frames. In a sample of 1,095
     differing frames (every 7th tick to 9,000, from the run before the T23MOD fix
     below), all but one differ only in the blue
     level of the dialogue box gradient: ours changes colour 2 lines earlier
     (for example lines 113/115 against 115/117), i.e. one timer-0 match earlier, in
     the micro-DMA palette effect above. Method: `work/cmp/v_*` raw frames, per-pixel
     classification. Confidence: confirmed (the shift); cause likely in how the
     micro-DMA start and timer-0 phase interact (`src/cpu/tmp95c061.cpp`), not
     changed here.

### Fixes made

- **T01MOD (0x24) and T23MOD (0x28) read back what was written** (`Cpu::read_byte` /
  `Cpu::write_byte` in `src/ngpc/machine.{h,cpp}`; the boot state writes them through
  that path in `hle_bios.cpp`). MAME's core returns 0 for them. CF2 sets up its DAC
  sample player at 0x2564C2-0x2564D3 by `and (0x28),A` / `or (0x28),A`, so with a 0
  read timer 3 lost its T1 clock and was left counting timer 2; when the jingle
  stopped timer 2 (frame 100) timer 3 stopped, the Z80 got no more ticks and there
  was no music in the story at all (before: 117 Z80 interrupts and 52 PSG writes in
  2,400 frames; after: 9,977 and 49,498; Mednafen plays music from 2 s on). The
  story music now starts and runs in step with Mednafen's (envelope
  cross-correlation over 38 s: lag 0) and the strongest frequency agrees in 9 of 15
  half-second windows checked (the others pick a different partial of the same
  chord; not chased). Method: `--reg-trace`, `--wav`, Mednafen
  `-soundrecord`. Confidence: confirmed that the game needs the read-back; that the
  TMP95C061 registers are readable is likely (Mednafen keeps them readable and the
  game, written for the hardware, relies on it). Unit test `timer_mode`.
  This changes CPU timing (the main CPU now services the sound queue), so the card
  draws in the first duel changed; the scripts were reworked to not depend on them.
- **Audio mix levels**: PSG 0.26 (was 0.5) and DAC 100 per step (was 64), as
  `Options::psg_gain` / `dac_gain`. Measured against Mednafen's recording of the
  same input: DAC-only windows (title jingle) were 0.61-0.65 of Mednafen, and
  PSG-only windows (story music, 34 one-second windows) 1.94x (median). After the
  change the median ratio over the first 39 s is 1.006 (per-window 0.91-1.25) and
  the peaks are 12,300 against Mednafen's 12,969. Confidence: confirmed against
  Mednafen; hardware levels not measured.

### Not changed, for the owners

- `src/cpu/` (MCU): lost timer-2 interrupt requests (above); micro-DMA/timer-0 phase
  of the palette gradient (above); T01MOD/T23MOD read-back could move into
  `tmp95c061.cpp` itself (then the `Cpu` shadow can go). The recompiler runtime
  should keep the read-back too if it does not go through `Cpu::read_byte`.
- `src/ngpc/k2ge`: 0x8008 is quarter-line coarse. Making it per-instruction needs
  the CPU's position inside a slice; its direction (up as in MAME, down as in
  Mednafen) is unknown. Changing it changes every duel, so it was left for a
  decision.

## 2026-11-21 (later): more scripts, coverage of nine scripts

### New scripts

Method for every "reaches" claim: viewing `ngpc-run --png-every` frames (contact
sheets made by `work/game/shots.py`, `view.py`, `grid.py`) and, where noted, pixel or
RAM checks by script. Confidence: confirmed for the screens listed in
`tests/inputs/README.md`.

| Script | Reaches |
|---|---|
| `tutorial` | tutorial steps 2-7 in order (step menu highlight read at every menu by `work/game/tutcursor.py`: steps 2, 3, 4, 5, 6, 7 start at about frames 1,066, 1,850, 3,242, 4,412, 5,616, 7,010) |
| `capcom_duel` | new game with the CAPCOM starter; first duel, town map, main menu |
| `free_battle_win` | free battle against Haruna, WON (WINNER at 38,340, CARD GET), main menu; needs `--pin-reads` |
| `glossary_options` | all glossary entries (2 pages of 14), town map OPTION MENU, CARD MENU and its build menu (manual / auto / random), CARD ALBUM, map SAVE prompt |
| `world_map` | town map (background 16), CF SCHOOL rooms (club room, chairman's office, rooftop), a 240-move walk |
| `story_duel2` | JOYFUL PARK scene, story duel 2 against Fuwa (lost), the rematch |

`mkscript.py` gained `repeat N` ... `end` blocks (the three old scripts generate the
same `.txt` byte for byte; checked with `cmp`).

### Game facts found on the way (2026-11-21)

- Tutorial step menu: wraps both ways, the cursor starts on step 1 at every entry from
  the BATTLE menu, a held direction auto-repeats (8 steps in 120 frames), and B
  leaves the tutorial. B and down are ignored inside a step; demos run by themselves.
  Method: frames every 4/10 frames, `tutcursor.py`. Confidence: confirmed.
- Battle menu (てふだ しらべる かいせつ / こうげき のうりょく おわる): the cursor starts every
  own turn on HAND (てふだ); the grid wraps both ways (right from END goes to ATTACK, left
  from HAND to EXPLAIN); B moves the cursor to END TURN, or to HAND when it is already
  on END TURN. So "B, right, B" ends on END TURN from anywhere in the menu. Method:
  frames every 4 frames, `work/game/menucur.py`. Confidence: confirmed.
- One character per turn goes into play; a character card used after that (or onto
  an occupied slot) is a support attempt ("援護"), refused for a character that has
  just come into play or that is not a support partner ("このキャラでは援護できません").
  Playing a character adds its SP to the player's. A character just played cannot
  attack that turn. The hand list sorts with OPTION (NO., BP, SP, ABILITY, RARITY, ...;
  the order stays for the duel). When attacked, the prompt is 応戦する / REカード /
  応戦しない / しらべる with the cursor on counter; B does nothing there. Method: frames
  of `work/game/explore/free*.steps` runs. Confidence: confirmed for what was seen.
- HP: RAM 0x4C42 (player) and 0x4DE2 (opponent), in hundreds (word). Method: RAM per
  frame (`--oracle-dump`) matched against the shown HP at three frames
  (`work/game/findhp.py`); a second candidate pair 0x5150/0x51B0 also matched.
  Confidence: confirmed for 0x4C42/0x4DE2 (used to score 200+ duels).
- Free battle: only Haruna is open, 2000 HP each; a won free battle gives three new
  cards (CARD GET) and counts WIN 1 on the choice screen. Confidence: confirmed.
- Winning: `work/game/duel_eval.py` plays a duel script in several timing variants
  (frames added to a wait) and scores the HP words. Five turn-cycle designs (attack
  with all, defend only, attack with one, use every hand card, never counter) lost all
  40 unpinned free-battle duels (8 variants each); with the reads pinned the last
  design lost 23 of 24 variants and won one, which is `free_battle_win` (HP 500
  against 0). Story duel 2 against Fuwa: 0 of 16 pinned
  variants won. The losing pattern seen in frames: the opponent attacks with several
  characters while the player has at most one ready, and the player's attacks are
  countered. Confidence: confirmed (counts); the reason is likely.
- Town map: the player walks along roads by held directions; a label in the top-left
  corner names a place when the player stands on it; A enters. Only CF SCHOOL (rooms:
  club room with a practice-duel offer, chairman's office, rooftop) and JOYFUL PARK
  (story scene, then story duel 2) are open after the first duel. Method: 8 random
  walks of 400 moves with label detection (`work/game/walks.py`, `labels.py`).
  Confidence: confirmed for these walks; other places may need story progress
  (likely: losing story duel 2 leads to a rematch, not on).

### Coverage of the nine scripts

Method: `tools/game/run_cov.sh` (`work/build-game/ngpc-run --coverage`, the build
with the other workers' timing changes as of this run), then `tools/coverage_diff.py
... --keep (the committed list) --write-runtime config/runtime_functions.txt
--per-script`. Confidence: confirmed as measurements.

- **Known ROM functions reached: 1,537 of 3,589 (42.8%)**, up from 1,294 (36.1%):
  FUN 875/1,575, cont 602/1,782, tbl 37/141, thunk 11/43, int 8/17, caseD 2/29.
- Ghidra-decoded ROM instruction bytes executed: 109,885 of 286,688 (38.3%);
  38,558 instruction starts in ROM; 2,532 starts Ghidra did not decode; 4,333
  instructions outside every function body in 180 runs.
- Per script (reached / reached by no other script): story_duel 1,088 / 0, deck_save
  1,205 / 50, reload 451 / 0, tutorial 625 / 102, capcom_duel 1,147 / 18,
  free_battle_win 949 / 66, glossary_options 511 / 7, world_map 410 / 0, story_duel2
  967 / 19.
- `config/runtime_functions.txt`: 475 entries (465 runtime-only targets of these runs,
  130 of them new, plus 10 entries of the earlier runs that these did not reach,
  kept by the new `--keep` option). story_duel now reaches 1,088 functions where it
  reached 32.2% (about 1,156) before: its duel plays differently under the current
  CPU timing, which is also why 10 old entries went unreached.
- `cf2-verify` with the regenerated code: `story_duel` LOCKSTEP OK for 47,362 frames
  (99.594% native; the ROM fallback is 3.3 M steps at 0x20284B-0x202869, a run of
  `ld (XIX+),WA` that is probably entered by a computed jump into its middle; not
  chased).

### Not reached

- Shop / card packs and the trade machine: not open on the town map at this point of
  the story (above).
- Card routines 0x211D6F / 0x211D83 (rarity) and 0x24CD53 are not called by any script;
  they are checked by synthetic cases only (`docs/notes-game.md`).
