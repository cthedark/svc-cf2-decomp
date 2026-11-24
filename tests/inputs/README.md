# Input scripts

Scripts that drive Card Fighters 2 through the game for coverage runs and oracle
comparisons. They are our own work and contain no ROM data.

- `*.steps` are the sources: relative timing (`wait`, `tap`, `hold`, `cut`, `mark`,
  `include`), documented in `mkscript.py`.
- `*.txt` are generated from them with `python3 tests/inputs/mkscript.py X.steps X.txt`.
  They use the plain `FRAME BUTTONS` format that both `ngpc-run --input` and the
  hooked Mednafen oracle (`work/oracle/run_cvs.sh`) read. Regenerate after editing a
  `.steps` file; `tools/game/run_cov.sh` does this for every script.
- Frame numbers below are 0-based input frames as `mkscript.py` prints them (`mark`),
  checked by viewing `ngpc-run --png-every` frames on 2026-11-21.

The timing was found by looking at frames, and the game's card draws depend on its
random numbers, which mix in the raster position (see `docs/notes-coverage.md`). A
change to CPU or machine timing can therefore change a duel. The scripts are built
to survive that: the duel is played by a generic turn cycle with enough repeats to
finish any duel, and the way back to the main menu goes through the town map's
OPTION menu instead of a fixed frame. The same scripts work with and without
`ngpc-run --pin-reads` (oracle runs).

## Scripts

| Script | Run with | Purpose | Reaches |
|---|---|---|---|
| `story_duel` | fresh cart (no save) | New game through the first duel and back to the main menu | see below; about 47,300 frames |
| `deck_save` | `--save PATH` (file absent at start) | `story_duel`, then deck work, deck building, card album, save | about 51,000 frames; ends on the main menu after "saved" |
| `reload` | `--save PATH` with the file `deck_save` wrote | CONTINUE from the save, inspect it, battle menu, glossary, town map | about 3,200 frames |
| `tutorial` | the `deck_save` save | battle menu -> TUTORIAL, steps 2 to 7 | about 8,900 frames |
| `capcom_duel` | fresh cart | `story_duel` with the CAPCOM starter deck | about 47,500 frames |
| `free_battle_win` | the `deck_save` save **and** `--pin-reads 2006e3,2006e7,200712,200716,20293f,202945` | FREE BATTLE against Haruna, **won** (WINNER, CARD GET), back to the main menu | about 39,900 frames |
| `glossary_options` | the `deck_save` save | every glossary entry (2 pages), town map OPTION MENU, CARD MENU (deck list, build options), CARD ALBUM, SAVE prompt | about 10,200 frames |
| `world_map` | the `deck_save` save | the town map (background 16): CF SCHOOL and its rooms, then a long walk | about 15,700 frames |
| `story_duel2` | the `deck_save` save | walk to JOYFUL PARK, story scene, story duel 2 against Fuwa (lost), the rematch starts | about 41,200 frames |
| `name_entry_rom` | fresh cart | the player's name entry: delete, type, voicing marks (one with no such form, は→ば→ぱ), page line both ways, typing when full, END, yes; then the story intro | about 2,330 frames; name "あぱ" + 3 katakana |
| `name_entry_deck` | the `deck_save` save | CARD MENU -> DECK NAME -> deck 1: B on an empty name ("stop entering?" no), voicing marks, typing past 10, delete, page line both ways, OPTION, END, yes | about 3,630 frames; ends on CARD MENU |
| `name_entry_latin` | fresh cart, `--lang lang/names-latin.json` | `name_entry_rom`'s start on the pack's grid: the name "Ann", then the rest of `story_duel` (`name_entry_story_tail.steps`): the name in dialogue, duel plates, save | about 47,700 frames |
| `name_entry_hangul` | fresh cart, `--lang lang/names-ko.json` | the same with jamo composed into "한별" (a jamo deleted and typed again) | about 48,300 frames |
| `name_entry_deck_latin` | the `deck_save` save, `--lang lang/names-latin.json` | deck 1 renamed "CF2" on the pack's grid, the deck list and deck building | about 2,400 frames |
| `cards_screens` | the `deck_save` save | CONTINUE, deck building, count mode, tab row, button bar, card album, card viewer pages 1 and 2, album page 2 (long waits after every press) | about 7,370 frames |
| `card_gift` | the `deck_save` save | DECK WORK -> カードをあげる -> CARD CHOICE: the gift list (page 0x2526F3) and its count mode (0x252799), the "これでいいですか?" prompt answered no, back out | about 5,180 frames (layouts worker, wave 8) |
| `name_entry_cursor` | the `deck_save` save | CARD MENU -> DECK NAME -> deck 1: the grid cursor off the grid from columns 5, 11, 16, up off row 0 and off the page line, OPTION on the grid, END, yes | about 2,250 frames (layouts worker, wave 8) |
| `deck_work_lit` | the `deck_save` save | DECK WORK with the cursor resting on each button: カードメニュー (1,466), カードをあげる (give-lit 1,696; sampled at 1,650), カードをもらう (receive-lit 1,926; sampled at 1,880), back to the main menu. For the highlighted-button inventory items: `cf2-gfx-scan --input tests/inputs/deck_work_lit.txt --save COPY --out work/gfx/scan/deck_work_lit --dump-at 1650,1880` | about 2,570 frames (bot worker, wave 10; frames viewed) |

The `name_entry_*` scripts' frames were checked by viewing `cf2-l10n-shot` frames
(2026-11-22, `--pin`); the pack scripts are timed for their own pack (text lengths change
the dialogue's timing).

Bot-recorded scripts (`bot_*.txt`, no `.steps` source): pads chosen by the duel/story
bot (`ngpc-run --bot story`, `src/bot/`, `docs/notes-duel.md`) and written by
`ngpc-run --record`. **They replay only under the machine timing they were recorded
with** (the interpreter in `work/build-bot`, 2026-11-22): any change to CPU or machine
timing deals other cards, the duels go differently and the presses stop matching. The
bot is the robust path; re-record with it after a timing change.

| Script | Run with | Recorded by | Reaches |
|---|---|---|---|
| `bot_shop` | fresh cart (no save) | bot of 2026-11-22, seed 1 | duel 1 won (frame 9,957), story duel 2 vs Fuwa **won** (32,412), teacher lost (58,294), Kido **won** (91,353), card shop: three cards exchanged for ししおう (92,495); ends at 100,000 |
| `bot_story` | fresh cart | bot of 2026-11-22 (wave 4), seed 1 | everything `bot_shop` reaches, Dogou won (112,242), Asou lost 8 times; ends at 300,000 |
| `bot_rooftop` | fresh cart | `bot_shop`'s pads to 100,000, then the wave 5 bot (`save=1,deck=1`) | Dogou won (112,228), Asou lost (133,585), town map OPTION MENU -> CARD MENU -> deck make (6 out, 6 in) -> けってい (135,313), OPTION -> SAVE (135,456); ends at 135,600. Writes the save `work/bot/rooftop1.sav` |
| `bot_grind` | `--save` a copy of `work/bot/rooftop1.sav` | wave 5 bot, `grind=6,save=1,deck=1`, seed 11 | the rooftop duel lost, BACK TO MAIN MENU, many FREE BATTLEs (CARD GET after each win), DECK WORK deck builds, STORY again; the rooftop duel **won** (564,991); saved (568,761), CLUB VANGUARD opens; ends at 569,000. Writes `work/bot/vanguard1.sav` |
| `bot_vanguard` | a copy of `work/bot/vanguard1.sav` | same, seed 26 | CLUB VANGUARD: シン **won** (51,387), place 7 opens, its duel **won** (90,122), saved (93,937), trade machine prompts; ends at 94,000. Writes `work/bot/place7_1.sav` |
| `bot_place8` | a copy of `work/bot/place7_1.sav` | same with `album=1`, seed 41 | main menu, DECK WORK, CARD ALBUM tour (both viewer pages of 95 cards), CLUB VANGUARD: opponent 11 **won** (39,119), saved (43,861); ends at 44,000. Writes `work/bot/place8b_1.sav` |
| `bot_trade` | a copy of `work/bot/place8b_1.sav` | same, seed 55 | card shop, the trade machine (a card out, 16,051), opponents 14, 7, 13, 15 won, places 10-12 and 14 (MUランド) open, opponent 21 lost (572,133), free battles; ends at 681,300. Writes `work/bot/place14_1.sav` |
| `bot_fresh_grind` | fresh cart (no save) | wave 6 bot, `deck=1,save=1,grind=3,freeup=1`, seed 7 (`work/build-bot6`) | duel 1 won (10,747; a replay reports 10,733), deck built and saved from the town map, Fuwa lost (55,528; replay 55,524), OPTION -> BACK TO MAIN MENU, three FREE BATTLEs won (CARD GET after each), DECK WORK deck build (162,662), STORY, saved (162,934); ends at 163,000. `cf2-verify`: LOCKSTEP OK for all 163,000 frames (2026-11-22) |
| `bot_zett` | a copy of `work/bot/place14_1.sav` | wave 5 bot, `grind=8,save=1,deck=1`, seed 61 (2026-11-22, `work/build-bot6`) | CF SCHOOL 理事長室: ゼット (opponent 21, 3000 HP each) **won** (35,552), story scenes, deck rebuilt (44,385), saved (44,528), place 9 opens; ends at 44,700. Writes `work/bot/zett1.sav` |
| `bot_trade7` | a copy of `work/bot/zett1.sav` | wave 7 bot, `deck=1,save=1,grind=6,freeup=1,trades=20,shopany=1`, seed 72 (2026-11-23, `work/build-bot7`) | Kido's card shop exchange (5,278), deck rebuilt (13,643), saved (13,752); the trade machine seven times in a row, 8 D cards each (cards out at 15,028 ... 20,528; the 7th is ギース, A, 1500 BP, with its card viewer), deck rebuilt with ギース (24,350), saved (24,459); ends at 24,600. Writes `work/bot/trade7_1.sav`. `cf2-verify --save`: LOCKSTEP OK for all 24,600 frames |
| `bot_opp12` | a copy of `work/bot/zett1.sav` | wave 7 bot, `deck=1,save=1,grind=8,trades=20,shopany=1`, seed 81 (2026-11-23, `work/build-bot7`) | Kido's shop, seven trades (the 7th gives ぜろごうき, A, 1500 BP), opponent 12 (place 9, 3000 HP each) lost 4 times with FREE BATTLEs against Haruna and deck rebuilds between, then **won** (632,486; 12 turns, HP 3000 to 0), deck rebuilt (638,623), saved (638,766); the next story duel, opponent 16 at place 14 (MUランド, from 653,900), lost (723,699); ends at 724,000. Writes `work/bot/opp12_1.sav` (its last in-game save is the one at 638,766). `cf2-verify --save`: LOCKSTEP OK for all 724,000 frames |
| `bot_opp17` | a copy of `work/bot/opp12_1.sav` | the unchanged wave 7 bot built in `work/build-bot10`, `deck=1,save=1,grind=8,trades=20,shopany=1`, seed 103 (2026-11-23, wave 10 run b103) | Kido's shop (6,203), three trades, opponent 16 (ロボマント, MUランド, 3000 HP each) **won** at the first try (34,085), opponent 20 **won** (68,558), opponent 17 lost 3 times with FREE BATTLEs (24 won) and deck rebuilds between, then **won** (566,482; 32 turns), deck rebuilt, saved (575,567); ends at 575,700. Writes `work/bot/opp17_1.sav`. A replay reports each duel 14 frames earlier |
| `bot_opp18` | a copy of `work/bot/opp17_1.sav` | wave 10 bot (`work/bot10/bin7`), `deck=1,save=1,grind=3,trades=20,shopany=1,retrade=3`, seed 425 | opponent 18 (G.レディ, 3000 HP each, from 7,162) **won** at the first try (43,826; 39 turns), 理事長室 and CFスクール屋上 scenes, deck rebuilt, saved (54,443), Kido's shop (58,681), two trades, saved (66,881); ends at 67,000. Writes `work/bot/opp18_1.sav` (two replays, interpreter and recompiled build: identical saves, `cmp`) |
| `bot_hints` | a copy of `work/bot/opp18_1.sav` | wave 10 bot (`work/bot10/bin10`), `hints=1,deck=1,save=1`, seed 441 | CF SCHOOL club room, menu 5035 援護のヒント, Zett's CARD CHOICE list, 27 support hints (SNK characters, 1,517-18,325), the CAP tab tried, 5093 ない (20,525); ends at 21,200. No new save |

The `bot_*` scripts after `bot_story` chain: each starts from the save the one before it
writes. Their header has a line `# save: work/bot/NAME.sav`, which
`tools/l10n/probe_all.sh` and `tools/game/run_cov.sh` read to start from a copy of that
save. The saves are not committed (`work/` is git-ignored); make them by running the
chain in order with `--save` (each replay writes a save byte-identical to the one the
recording run wrote; checked with `cmp` on 2026-11-22). `tools/bot/cut_rec.py` cuts a
bot recording at a frame and writes these headers.

`cf2-verify --save PATH` starts both machines from a copy of a save (read only), so the
chained scripts can be checked too: `bot_zett` (from place14_1.sav), `bot_trade7` and
`bot_opp12` (from zett1.sav) kept lockstep for all their frames (2026-11-23).

Checked: replaying `bot_shop` with `ngpc-run --input` reports the same duel results and
the exchange at the same frames (the bot in report-only mode,
`--bot story:after=999999999`), and `cf2-verify` keeps lockstep for all 100,000 frames.

Helper files: `story_prefix.steps` (shared start of the story and the first two
turns of the duel), `story_prefix_capcom.steps` (the same choosing CAPCOM),
`duel_cycle.steps` (one generic duel turn, about 2,190 frames), `duel_turn.steps`
(one own turn and one opponent turn of the free battle / story duel 2 cycle, about
9,300 frames), `deck_save_tail.steps` (everything after the main menu in
`deck_save`), `mkscript.py` (generator; `repeat N` ... `end` blocks).

Update (2026-11-22): the card shop is reached and used by `bot_shop` (below). The trade
machine is still not reached (the story first needs the rooftop trio beaten). Earlier
note: not reachable yet: the shop / card packs and the trade machine. At this point of the
story the town map has two places (CF SCHOOL, JOYFUL PARK; 8 random walks of 400
moves found no other). After a loss in story duel 2 the story starts the rematch, so
it most likely goes on only after a win, and the turn cycle loses that duel (0 of 16
pinned timing variants). See `docs/notes-coverage.md`.

### story_duel (fresh cart)

| Frames | Screen |
|---|---|
| 0-100 | boot, title fade-in, PRESS A BUTTON |
| 100 | A: NEW GAME / CONTINUE menu (only NEW GAME without a save) |
| 300 | A: NEW GAME; fade to the story |
| 430-3850 | story intro dialogue (A every 40 frames); name entry (the A presses type two kana after the default name RIKUTO; confirm yes); club room; SNK/CAPCOM deck choice (SNK); tutorial step 1 |
| ~3730 | B at the tutorial's step menu leaves the tutorial |
| 3850 | duel 1 against Haruna: battle intro, set-up, first draw; the first character is placed |
| 5730 | turn 1 battle menu: END TURN |
| 6516 | turn 2: HAND, first card, USE, move the arrow to the free slot, place |
| 6900-7216 | ATTACK with the first character, confirm, battle animation |
| 9016-46178 | 17 generic turn cycles (play first card, attack, end turn, A through the opponent's turn). The duel ends about frame 27,100 in a plain run (LOSER screen; Haruna then gives the card King) and about 33,700 with `--pin-reads`. The rest of the cycles advance the post-duel story and land on the town map |
| 46178-47302 | town map: OPTION MENU, BACK TO MAIN MENU, "save?" yes, "saved" |
| 47302 | main menu (STORY, BATTLE, DECK WORK, SAVE), cursor on STORY |

### deck_save (story_duel, then)

| Frames | Screen |
|---|---|
| 47584 | DECK WORK (card menu, give card, receive card) |
| 47728 | CARD MENU (deck list, BUILD DECK, USE DECK, CARD ALBUM, DECK NAME) |
| 47946-48998 | DECK MAKE for deck 1: move in the list, page left/right, sort (OPTION) twice, card detail, tab row (SNK/CAP/AC/RE), DECIDE |
| 49176-50054 | CARD ALBUM: list, card detail, pages, sort, tabs; back to DECK WORK |
| 50178 | main menu, SAVE |
| 50366-50694 | "save?" yes, "saved" |
| 50978 | main menu |

### reload (save from deck_save)

| Frames | Screen |
|---|---|
| 100-300 | title, CONTINUE |
| 514 | main menu |
| 780 | DATA SAVE screen shows the loaded record (CPU 0 won 1 lost, play time, album 30/424); answer no |
| 1136 | BATTLE menu (free battle, link exhibition, link deathmatch, tutorial, glossary) |
| 1436 | GLOSSARY, one entry |
| 2436 | STORY: town map; OPTION MENU; walk the map |
| 3208 | end |

### tutorial (save from deck_save)

| Frames | Screen |
|---|---|
| 514 | main menu |
| 692 | BATTLE menu |
| 958 | TUTORIAL step menu, cursor on step 1 |
| 1066 | step 2 (battle start); then steps 3 (hand), 4 (attack and counter), 5 (united attack), 6 (RE cards), 7 (deciding the winner), which ends at about frame 7,130; the rest of the presses run steps 1 and 2 again |

Each step pages its text with A and plays its demo by itself; when it ends, the step
menu comes back with the cursor on that step. The presses are pairs "down, A" with
varying gaps: inside a step the down does nothing; at the menu it moves the cursor to
the next step and the A starts it. If the menu came up between the down and its A,
the same step would run again, at another phase of the presses, so it cannot repeat
forever. Checked with `work/game/tutcursor.py` (the highlighted step at every menu).

### capcom_duel (fresh cart)

As `story_duel`; at the deck choice the 66th intro A picks SNK, the "SNK deck?"
prompt is answered no (right, A), the cursor goes to CAPCOM (right) and A, A choose
and confirm it (frames 3,070-3,230). The duel uses the CAPCOM starter (Capcom
characters in the hand list at 5,760); the script ends on the main menu at 47,462.

### free_battle_win (save from deck_save, pinned reads)

| Frames | Screen |
|---|---|
| 857 | FREE BATTLE: opponent choice (only Haruna, 2000 HP each) |
| 2,057 | first own turn: the hand list is sorted by card number once |
| 2,557-38,100 | turns of `duel_turn.steps` |
| about 38,100 | Haruna's HP reaches 0 (RAM 0x4DE2 in hundreds; player 0x4C42); WINNER at 38,340 |
| 38,400-39,400 | CARD GET: three new cards (ロックマンX, ゆりか, とうぼう) |
| 39,800 | main menu (the free battle screen shows WIN 1 on the way) |

Why the pinned reads: the deal depends on the raster position at six reads, i.e. on
CPU timing; with those reads returning 0 it depends only on the game ticks at which
the presses arrive, so this script plays the same duel on any CPU timing as long as
no lag frame moves a press to another tick. Blind turn cycles lost every unpinned
duel tried (40, over five cycle designs); with the reads pinned this cycle wins with a
101-frame title wait (and lost 23 of the 24 waits tried). `cf2-gamecheck` shows
the same duel, tick for tick, on a machine whose CPU timing differs (readable routines
installed).

### glossary_options, world_map, story_duel2 (save from deck_save)

Marks: glossary 992, glossary-done 7,408, map 7,908, option-menu 8,032, card-menu
8,196, album 8,946, map-save 9,906 (`glossary_options`); map 718, school 2,842,
office 3,010, rooftop 3,356, club-room 3,604, map-again 4,118 (`world_map`); park 1,714,
first own turn 3,314, the duel lost at about 39,300 and the rematch from about 41,300
(`story_duel2`). On the town map the player walks by held directions; the label in the
top-left corner names the place stood on, and A enters it.

## Running

```
python3 tests/inputs/mkscript.py tests/inputs/deck_save.steps tests/inputs/deck_save.txt
./build/ngpc-run --rom ROM --frames 51040 --input tests/inputs/deck_save.txt --save work/deck_save.sav
cp work/deck_save.sav work/reload.sav
./build/ngpc-run --rom ROM --frames 3270 --input tests/inputs/reload.txt --save work/reload.sav
```

`tools/game/run_cov.sh` runs all nine and the `bot_*` scripts (`BOT=0` leaves those out;
`OUT=DIR` picks the output directory) with `--coverage` (the scripts that need
a save get a copy of the one `deck_save` writes; `free_battle_win` with
`--pin-reads`). Then:

```
python3 tools/coverage_diff.py work/game/cov/*.cov --bodies work/cov/ghidra/bodies.txt \
    --instr work/ghidra/out/instr_index.txt --keep config/runtime_functions.txt \
    --write-runtime config/runtime_functions.txt --per-script
```
