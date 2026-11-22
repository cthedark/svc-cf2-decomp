# Input scripts

Scripts that drive Card Fighters 2 through the game for coverage runs and oracle
comparisons. They are our own work and contain no ROM data.

- `*.steps` are the sources: relative timing (`wait`, `tap`, `hold`, `cut`, `mark`,
  `include`), documented in `mkscript.py`.
- `*.txt` are generated from them with `python3 tests/inputs/mkscript.py X.steps X.txt`.
  They use the plain `FRAME BUTTONS` format that both `ngpc-run --input` and the
  hooked Mednafen oracle (`work/oracle/run_cvs.sh`) read. Regenerate after editing a
  `.steps` file; `work/cov/run_all.sh` does this for every script.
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

Helper files: `story_prefix.steps` (shared start of the story and the first two
turns of the duel), `duel_cycle.steps` (one generic duel turn, about 2,190 frames),
`deck_save_tail.steps` (everything after the main menu in `deck_save`),
`mkscript.py` (generator).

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

## Running

```
python3 tests/inputs/mkscript.py tests/inputs/deck_save.steps tests/inputs/deck_save.txt
./build/ngpc-run --rom ROM --frames 51040 --input tests/inputs/deck_save.txt --save work/deck_save.sav
cp work/deck_save.sav work/reload.sav
./build/ngpc-run --rom ROM --frames 3270 --input tests/inputs/reload.txt --save work/reload.sav
```

`work/cov/run_all.sh` runs all three with `--coverage` and calls
`tools/coverage_diff.py`.
