# Duel bot notes (wave 4)

A dated evidence log for the duel/story bot (`src/bot/`, `ngpc-run --bot`). Each
claim gives its method and a confidence: **confirmed** (checked by running it),
**likely** (follows from code reading or several observations), **guess**.
Corrections go below the original claim; nothing is deleted. Addresses are CPU
addresses. Frames are 0-based input frames of the run named.

Tools used (all write under `work/bot/`, git-ignored): `ngpc-run --oracle-dump`
(RAM per frame), `work/bot/ram.py` (hex/changes/watch over a dump), `find.py`
(value search), `tasks.py` (task chain), `textat.py` / `menus.py` (which text id a
pointer is in; every menu record with its items), `places.py` (town places),
`mapmove.py` (town position per frame), `ngpc-run --bot watch[:brief]` (logs the
decoded state whenever it changes), the linear disassembly `work/data-dasm/linear.txt`.

## 2026-11-22

### Duel state in RAM

The clean map is in `docs/formats.md`, "Duel state (RAM)". Evidence:

- **Player records 0x4C40 (player) and 0x4DE0 (opponent), 0x1A0 bytes each.**
  `lda XDE,0x4c40` / `lda XDE,0x4de0` appear 960 and 970 times in the code; the duel
  set-up at 0x2134BE writes +0x00 (from 0x42C7 + 0x5AF0) and +0x02 HP (from 0x42E4).
  +0x02 = HP / 100 and +0x04 = SP matched the screen at frames 6000-7400 of
  `story_duel` (HP 1000/1000, SP 2 and 6, 12 after a second character). Confirmed.
- **Hand +0x60, deck +0xC8, discard +0x130**: a u16 count then u16 card numbers.
  Frame 6000: hand count 5 + cards 27, 70, 96, 118, 115 (the hand list on screen),
  deck count 44 (50 - 5 - 1 in play); after Alfred was KO'd the discard held
  `01 00 10 00` (1 card, number 16). Confirmed. Entries past the count are stale
  (0x4C80-0x4D07 holds leftovers of an earlier screen). Confirmed.
- **Field slots +0x18 + 0x18 * i, i = 0-2** (code 0x215F6B: `lda XIX,XDE+0x18`,
  then 3 x (cursor << 3)). Slot: +0x00 card (0xFFFF empty), +0x02 current BP / 100
  (Alfred 200 -> 100 after a countered attack; damage stays), +0x04 three support
  words (compared with the record's support list at 0x216077), +0x0A flags (0x08
  while just played, 0x10 in a battle, 0x40/0x80 in united attacks), +0x0B flags,
  +0x0C state, +0x0D target of a counter (opponent slot) or 0xFF. Confirmed for the
  card, BP, state and target; flags are likely.
- **Slot state +0x0C**: the attack command dispatches on it through the table at
  0x216BB0: 1 -> 0x216DF1 (attack allowed), 2 -> 0x216D91 shows text 1052
  "硬直中のキャラは攻撃できません" (frozen), 3 -> 0x216DAF shows 1036 "場に出たばかりの
  キャラは攻撃できません" (just played), 4-7 -> 0x216C35. Runs: 3 after playing, 1 at
  the next turn, 4 when chosen as a solo attacker, 5/6 for the two members of a
  united attack (opponent's 201 and 170 at frame 18780 of the first bot run), 8 when
  chosen to counter, 2 after attacking. Confirmed.
- **Duel globals 0x4B80-0x4B9F**: 0x4B80 the side whose turn it is (0 player, 1
  opponent; `cp (0x4b80),0` picks XDE everywhere), 0x4B81 turn number, 0x4B82 a
  pacing step (0-3, not used). 0x4B94 card list widget: +0 index, +1 count, +2 row in
  the 5-row window, +4 u16 pointer to the list (0x4CA2 = the player's hand) (code
  0x21949C reads `(list + 2 * index)`; 0x2194BE moves it). 0x4B9A field cursor for
  placing, choosing an attacker and choosing a counter (0-2 the deciding side's own
  slots, 3-5 the other side's; code 0x2160E0). 0x4B9C the second cursor: the target
  attacker of a counter (3-5, code 0x217914 stores the first bit of the mask & 0x38)
  and the second member of a united attack (0-2; RAM dump of frames 14280-14361 of
  the bot run, left presses gave 0 -> 2 -> 1 -> 0). Confirmed.
- **Which screen is up: the text pointer.** 0x4110 (u32) is the text renderer's
  string pointer, left just past the last byte drawn; the string containing it
  names the screen (the battle prompts are texts 1000-1223: 1027 "カードを選んで
  ください", 1060 "出す場所を選んでください", 1046 "攻撃するキャラを選んでください", 1043
  "応戦するキャラを選んでください", 1039 "どのキャラに応戦しますか?"). Menus: 0x416D bit 0
  set while a menu record is up, 0x4174 the record's first item (its text id names
  the menu: 1200 battle menu, 1201 counter menu, 1202/1203 solo/united, 1204
  use/data, 1206-1216 yes/no), 0x416A the cursor item, 0x4168 the record's item count
  byte. The menu flag stays set through the animation a yes/no starts. Method:
  `--bot watch` over `story_duel`; ring 0x4140 also holds the shown text ids (they
  are pushed as arguments by 0x206842) but mixed with insert arguments. Confirmed.
- **Scene task**: the task chain starts at 0x4000 (+0 continuation, +6 next, +8 =
  0xFF ends; walker 0x200158). The second task is the scene task: 0x4380 during a
  duel (battle menu wait 0x214D51, counter menu 0x21500A, hand list 0x215883, place
  0x215C19/0x215C27), 0x4200 the story interpreter (0x20835E dialogue, 0x208764 a
  sub-screen such as CARD GET, 0x208020 waiting while the town map runs). Confirmed.
- **Input**: the game reads held buttons at 0x4FDA, new presses at 0x4FDB and
  auto-repeat at 0x4FDD (0x2008A7-0x200914), so a press needs a release before it
  counts again. Confirmed by code; the bot holds 3 frames and releases 5.
- **Ending an attacker choice**: with an attacker chosen and another still able to
  attack, the game waits for more; OPTION goes on to the attack (0x216ADF tests
  0x4FDB bit 6, OPTION), B undoes. Confirmed (bot run: the turn-5 attack waited until
  OPTION was pressed).

### Town map

- Player position: words 0x40C2 (x) and 0x40C6 (y) of task 0x4080; nodes are
  8 pixels apart; a tapped direction walks one road segment (9 frames for 8 px,
  diagonal roads move x and y together). `mapmove.py` over `story_duel` frames
  22000-24500. Confirmed.
- Place under the player: 0x4287 (0xFF none), set by 0x20BD73: map number 0x4220
  (0x10 = the town) indexes the table at (0x287104) = 0x287108; each entry {u16 x,
  u16 y, u8 w, u8 h, u8 place, u8 pad}, 0xFFFF ends; inclusive bounds; a place counts
  only if story flag 0xC8 + place is set (0x209727: bit array at 0x5A64, flag n =
  byte n >> 3, bit n & 7). Town places: 9, 14, 11, 5, 7, 6, 0, 10, 12, 8; open after
  the first duel: 0 (CF SCHOOL, 144-176 x 96-112) and 5 (JOYFUL PARK, 112-136 x
  144-160); 6 (128-152 x 216-232) opened after the story duel with the teacher.
  Confirmed (`places.py`, bot runs).
- The town-map task waits at 0x20927C; the story task waits at 0x208020 while the
  map has the input (it runs place menus such as 6201 at 0x20835E with the map
  task still in the chain). Confirmed.

### Bot runs

- Run 1 (`work/bot/run1*`, `--bot duel` after `story_duel2`'s walk): story duel 2
  against Fuwa **won** at frame 31,008 after 27 turns, HP 2000 to 0. Confirmed
  (log, frames).
- Run 3 (`work/bot/run3*`, `--bot story` from the `deck_save` save, 200,000
  frames): Fuwa lost 4 times (HP 0 vs 200, 400, 100, 1000), won the 5th (frame
  170,906); then the story sent the player back to CF SCHOOL (teacher, story duel
  won in 8 turns at 183,917), place 6 opened, the bot walked there and a duel
  started at 187,354. Confirmed (log).

### Bot design (src/bot/)

- **Hook** (`src/apps/ngpc-run/main.cpp`, the only file outside `src/bot/` changed):
  `--bot SPEC` makes a `cf2bot::Bot` from `make_bot`; before every frame
  `bot->next(memory, frame, scripted_pad)` returns the pad; `--record PATH` writes
  the pads as an input script; `--bot-log PATH` is the bot's log; the run stops
  when `bot->done()`. The bot only reads memory (`cf2bot::Memory`, a `peek`
  wrapper); it never writes it. `CMakeLists.txt` includes `src/bot/bot.cmake` and
  links `ngpc-run` with `cf2bot`.
- **Perception** (`game_view.*`, `rom_data.*`, `town.*`): per frame, the decoded RAM
  above plus the ROM's text table (text id of the string at 0x4110) and card records.
  `--bot watch[:brief]` only logs it (used to map the RAM).
- **Pacing** (`policy.cpp`): a press is held 3 frames, then 5 frames of nothing;
  then the bot waits until its "screen signature" (scene task continuation, text
  pointer, menu flag and cursor, list cursor, field cursors, side, turn, town
  position) has been unchanged for 3 frames. Every choice is made by moving the
  game's own cursor variable to the wanted value and checking it moved (menus by the
  menu record's up/down/left/right links, `menu_nav.*`); nothing depends on frame
  timing. Guards: an A on a screen that stays up (yes/no through its animation) is
  not repeated for 240 frames; the same A twice on an unchanged screen becomes B
  (a card's data page keeps the list text); a cursor that will not reach its target
  in a few presses takes what it has.
- **Duel decisions** (`duel.*`, pure functions, unit-tested in `bot_tests.cpp`):
  play the most valuable character (BP + 30 x SP) into a free slot; support a ready
  partner (+300) once a turn; use the action cards it understands (きあいだ!,
  しゅりゅうだん, くにうみのホコ, えんごこうげき, いのり when HP <= 1500, まねきネコ with a
  small hand, ショータイム with two characters, ファイト! with a frozen one, でんこうせっか
  before a 2+ attack, えんごしゃげき on an opponent it KOs, かくせい to lift an attacker
  over every blocker); then **attack** with the option that scores best: every
  subset of ready characters solo, and with 5 SP every ordered united pair, each
  scored against the opponent's best counters (exhaustive, at most 3 x 3)
  as HP damage (weighted 0.6-1.4 by the defender's HP) + BP and KOs (250 each)
  taken minus lost, minus 60% of what the opponent's whole field could then do to
  the characters left home; a line that wins against the best defence scores
  100,000. **Being attacked**: optional reaction card first (ロボットパンチ on an
  attacker it KOs, バカンス on a blocker it lifts over the attacker, しっかりせんか with
  2+ frozen, せいえん under 1000 HP); then the counters that leave the attacker the
  least by the same scoring (a united attack is one group, countered through its
  leader, the member with state 5).
- **Story** (`policy.cpp`): dialogue A after 30 + (seed % 17) stable frames; name
  entry OPTION; the tutorial step menu B; CARD GET B; place menus: rooms each once
  then "外にでる", the revisit talks 5000-6199 (optional duels) declined, two-item
  choices yes; Kido's / the trade shop's 対戦する/ショップ choice the shop once.
- **Town** (`town.*`): the place rectangles and open flags are read from ROM/RAM; the
  roads are learned online (`TownWalker`: per node and direction, where the tapped
  direction led; breadth-first over the known roads, otherwise to the untried road
  nearest the target). Target: the most recently opened place visited least since
  the story flags last changed (0x5A64-0x5AE3).
- **Card shop**: the want list takes the cursor's card; in the give list (task
  continuation 0x24BF53/0x24BF74) each card in turn: A, RIGHT up to 3 times, A, until
  three are chosen; A then goes to the confirmation. One exchange per run.
- `seed` varies the dialogue and battle-message waits, which moves presses to other
  frames and so changes the cards dealt (the game stirs its random numbers with the
  frame counter, 0x200700); used to evaluate the duel play over many deals.

### Results

- Story duel 2 against Fuwa from the `deck_save` save, 16 seeds (`tools/bot/eval.sh`):
  rule-based first version 2 of 6; final version **9 of 16 won** (ev7). Confirmed.
- Fresh cart, the final bot alone (`work/bot/final100.*`): duel 1 won (frame 9,971),
  Fuwa won at the first try (32,419), teacher lost (58,308; the story goes on
  anyway), Kido won (91,367), **card shop exchange of three cards for ししおう**
  (92,497, text 569 "キャラカード「ししおう」を入手しました"). Confirmed (log, frames).
- Then CF SCHOOL rooftop: the trio scene, Dogou won (112,242), **Asou lost every
  time** (8 tries in 300,000 frames; 0 of 4 distinct deals from frame 113,000,
  `work/bot/eval_from.sh`; Asou keeps 900-1,400 HP). The story needs the trio
  beaten before the trade machine shop (texts 3938-3947), so the trade machine was
  not reached. Confirmed.
- Duel results are reported 14 frames later by a live bot than by a replay of its
  recording (the live bot does not read RAM during its own press/release frames);
  the game itself is the same. Confirmed (`bot_story` replay: every result 14
  frames earlier, same outcomes).

### Open issues

- Asou (and harder opponents): the SNK starter deck (200-500 BP) loses to 500-600 BP
  characters with abilities. Next: collect cards (accept the optional duels,
  `freeduels=1`, FREE BATTLE) and build a deck (DECK WORK; the auto builder needs 50+
  character cards, text 46), or play the reaction/action cards that need two-step
  choices.
- The trade machine (texts 572-576) is not handled; its screens were never reached.
- Counter answers after united attacks are understood only as far as text 1075
  ("一番手のキャラを選んでください"); the bot gives up countering an attack whose
  follow-up keeps returning to the target choice.
- Action cards with list choices (ベストショット, けんきゅう...) and most reaction
  cards are not used; the duel menu ABILITY (■ abilities) is never used.
