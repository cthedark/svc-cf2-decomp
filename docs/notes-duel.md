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

## 2026-11-22 (wave 5): card collection, deck building, saving

Goal of the wave: reach more screens with text so `cf2-l10n-probe` measures their room.
Tools (`work/bot5/`, git-ignored): `series.py` (value changes of RAM bytes over a dump),
`changed.py` (bytes that differ between two frames), `cand.py` (bytes holding given values
at given frames), `owned.py`, `findcoll.py`; dumps from `--oracle-dump` or the bot's
`dumpfrom/dumpto/dumppath` options. Committed: `tools/bot/layout_counts.py` (measured
room by kind, before/after).

### Menus outside the story: cursor at task record +0x38

- `--bot watch:brief` now prints the whole task chain (record:continuation/byte +0x38).
  Over `deck_save` and `free_battle_win` the menus outside the story keep their cursor
  in their own task record at +0x38. Main menu: scene task 0x4400 waiting at 0x246AA7,
  cursor 0x4438 (0 STORY, 1 BATTLE, 2 DECK WORK, 3 SAVE; one down moved it 0 -> 1 at
  frame 516 of `free_battle_win`, and 0 -> 1 -> 2 at 47,303/47,337 of `deck_save`). The
  BATTLE menu (0x246D02) and DECK WORK (0x247023) run in the same task and use the same
  byte (0 on entry). CARD MENU: task 0x4380 waiting at 0x248BC0, cursor 0x43B8 (DOWN
  from デッキを組む gave 2 = カードアルバム at 49,033). Deck choice 1-4: 0x248BFF.
  Free battle opponent choice: a child task waiting at 0x2480B7. Confirmed (dumps).
- Town map OPTION MENU is the text menu 800 (カードメニュー / セーブ / メインメニューに戻る);
  セーブ asks text 30 (yes/no, cursor 0x416A, starts on いいえ), then shows text 31.
  メインメニューに戻る asks the same text 30 first. Confirmed (bot runs, frames).

### Deck make (manual deck building)

Method: dump of `deck_save` frames 47,200-51,000 (`dumpfrom`), screenshots
(`--png-every 20`), `series.py`. Confidence: confirmed unless noted.

- The deck make screen is a task (0x4800 in `deck_save`, 0x4600 from the town map) whose
  continuation names the mode: 0x24918C card list, 0x2491AD one card's count (the count
  shows arrows), 0x24910A the tab row (SNK / CAP / AC / RE), 0x24921D sorting (OPTION),
  0x249394/0x24945F the けってい / やめる / くずす menu (B from the tab row; the cursor
  starts on けってい).
- Record: +0x38 the list row 0-7 (in the tab row: the tab), +0x42 u16 the card under the
  cursor, +0x47 the page, +0x4F the list row kept while in the tab row, +0x52 the deck
  total (50). DOWN from row 7 wraps to row 0 of the same page; LEFT/RIGHT in the list
  change the page (page 0 LEFT -> the last page, 2 for the SNK starter's 23 cards).
- 0x510E + card: copies in the deck being edited (sum 50, 29 nonzero for the SNK
  starter); 0x64F6 + card: copies owned with bit 7 set (0x81 / 0x82), valid while a card
  list is up (the same tables the card shop's give list uses, 0x252E81).
- In the count mode LEFT takes a copy out and RIGHT puts one in (counts verified in RAM
  after each press by the bot); A goes back to the list. B in the list goes to the tab
  row; RIGHT there moves to the next tab and A goes back into the list; B in the tab row
  opens the けってい menu.

### Bot additions (src/bot/)

- `deck.{h,cpp}`: `plan_deck(owned, cards)` picks 50 cards: characters by BP + 30 x SP
  (+50 for a passive ● ability), at most 40, every copy owned; then at most 10 of the
  action/reaction cards the duel code plays (ranked); then fills. Unit test `bot_deck_plan`.
- Deck building (`deck=1`): after every duel won and every shop exchange the next town
  map frame opens OPTION -> カードメニュー -> デッキを組む -> deck 1 (or, at the main
  menu, DECK WORK -> CARD MENU ...). In deck make it reads both tables, plans, then takes
  cards out tab by tab, page by page, row by row (pass 1) and puts them in (pass 2), then
  けってい. A tab with one page is detected by RIGHT leaving the page unchanged.
- Saving (`save=1`, `saveat=F`): OPTION -> セーブ -> yes after every duel won / card got,
  and once at the first map at or after frame F. `ngpc-run --save` writes the file at the
  end of the run, so a run's save is its last in-game save.
- Free battles (`grind=N`): after a story duel lost, OPTION -> メインメニューに戻る (yes to
  save), BATTLE -> FREE BATTLE -> the first opponent, until N are won (at most 3N + 2
  tried); after each the CARD GET viewer (task at 0x24E886) is closed with B; then DECK
  WORK (deck rebuilt) and STORY. The CARD GET rule now needs that task: text 64 stays in
  the text pointer after the viewer closes, and B on the next duel's set-up screen did
  nothing (the bot stalled on "first-select" in an early run).
- Optional duels (`freeduels=N`): up to N accepted; at the club room (menus 5031/5035)
  Haruna and Zett alternate; CF SCHOOL's rooms menu then offers the club room only.
  **Practice duels give no cards**: two practice wins against Haruna went straight back
  to "もう1度、練習しますかぁ?" (frames 16,614-17,637 of `work/bot5/w/f1`, viewed).
  Free battles give three cards per win (CARD GET). Confirmed.
- Duel end: a duel now also ends as soon as a screen that only follows a duel is up
  (CARD GET viewer, free battle choice, main menu, town map). Before, the 60-frame
  out-of-duel count ran only on frames the bot read (not during its own presses), so a
  free battle's result was logged after the next battle had already been chosen.
- Counter menu loop: on one opponent's turn the counter menu answered every 応戦する with
  "攻撃中のキャラはいません" (no attacker) for 200,000 frames (`work/bot5/w/g1`, turn 46
  of a free battle, after an ability target choice 1081). After 6 visits of the same
  attack's counter menu the bot now takes 応戦しない, and B after 12.

### Story progress (wave 5 runs)

Method: `ngpc-run --bot story:...` runs, logs `work/bot5/w/*.log`, frames viewed
(`--png-every 1000`, contact sheets). Each milestone is a recorded script in
`tests/inputs/` that starts from the save the previous one writes (`# save:` header).
Replaying each script with the bot in report-only mode gives the same duel results and
writes a save byte-identical to the one the live run wrote (`cmp`, all four). Confirmed.

| Script | From | Reaches |
|---|---|---|
| `bot_rooftop` | fresh cart | Asou lost (133,585); first deck build; saved -> `work/bot/rooftop1.sav` |
| `bot_grind` | rooftop1.sav | free battles (each win: CARD GET, 3 cards), 5 deck builds (85 -> 125 cards), the rooftop duel **won** at 564,991 (HP 2000 to 0), saved -> `vanguard1.sav`; CLUB VANGUARD (place 8) opens |
| `bot_vanguard` | vanguard1.sav | シン (opponent 10, 3000 HP each) **won** at 51,387; place 7 opens (the trade machine shop); the duel there won (90,122); saved -> `place7_1.sav`; trade machine prompts 572/573 |
| `bot_place8` | place7_1.sav | album tour (95 cards); CLUB VANGUARD again: opponent 11 **won** (39,119); saved -> `place8b_1.sav` |

- With the starter-based deck the rooftop duel was lost 8 of 8 (wave 4). After free
  battles and deck rebuilds: seed 11 won it after 3 losses (the deck then held 125
  owned cards' best 50); other seeds (3, 5, 12-14) were still losing when stopped, or
  stalled on bugs fixed since (below). Confirmed (logs).
- Free battles (the bot takes the opponent under the cursor; which opponents the list
  offers later in the story was not examined): 76 won,
  15 lost over the runs h11-h14, w32, w33, x42 (counted from the logs' "(free battle)"
  results; the h runs still logged some free battles untagged, so the true counts are a
  little higher). A free battle lost is replayed at once without the opponent choice.
  Confirmed.
- Trade machine (place 7, menu 5501 対戦する / トレードマシン): rarity choice (text 572,
  task waiting at 0x21017E; A takes the default D), then the CHANGER list (text 573) with
  the same record as the card shop's give list (+0x40 mode, +0x42 card), "0/8" for
  rarity D. With 8 chosen: 574 (yes/no), 575 searching, 576 "カードが出てきました" with a
  "CARD OUT PUT!" picture (frames 100,000-420,000 of `work/bot5/w/w26`, viewed). The
  card got is not identified. The CHANGER task stays in the chain under the result, so
  the result needs its own A (a bug that stalled two runs, fixed). Confirmed.
- After opponent 11 the walker went between CLUB VANGUARD and CF SCHOOL forever: a flag
  byte changes on every visit, so "story flags changed" reset the visit counts each
  time. Visits now reset only when a duel was won or a place opened since the last reset.
- Stalls seen and fixed (each ran 100,000s of frames): a card viewer opened from a duel
  list (0x24D944 / 0x24D9CB, A on a character in the opponent's hand list of text 1308)
  is closed with B; the same message staying up under A cycles B, DOWN, A; a hand-list
  card whose A never goes is given up for the turn; text 1104 "このターンの間は攻撃
  できない!" counts as a refusal and an attack chosen 3 times in a turn stops attacking;
  deck make that ends at 49/50 ("デッキが 50まいになっていません") plans again with the stuck
  card capped.

### Further: trade machine done, MUランド reached (`bot_trade`)

- `bot_trade` (from `place8b_1.sav`, seed 55, frames as in the script): Kido's card
  shop exchange (11,636); the **trade machine**: rarity D, 8 cards put in, a card out
  (16,051; in seed 51's run the card was the action card けんきゅう, CARD GET picture
  viewed); JOYFUL PARK opponent 14 won at the third try (302,640); opponents 7 and 13
  won; places 10, 11, 12 open; opponent 15 won at the second try (541,483); **place 14
  MUランド opens** (546,761; rooms menu 6202 C.O.Fアジト / 外にでる, frame 549,000) and
  the duel against **ゼット (opponent 21, 3000 HP each) is lost** (572,133; set-up at
  552,000, both frames viewed); free battles and deck rebuilds; saved (681,179).
  Seed 51 reached the same point (place 14 at 726,996, lost to opponent 21). Album:
  142/424 cards collected at 549,000 (screen). Confirmed (logs, frames).
- Leaving the trade machine: after the card, the CHANGER list comes back (0/8). B there
  goes to its tab row (task waiting at 0x24BA16), B there to the RECYCLE rarity prompt
  (D x8 / C x4, task at 0x21017E), B there out. A at either goes back in, which is what
  the dialogue rule did. Method: scripted presses after the trade
  (`work/bot5/w/exb.txt`, `exc.txt`, `--bot watch:brief`). Confirmed.
- The trade result screen never settled for the bot: its animation changes the duel
  RAM (0x4B80-0x4B9F) every frame, which was part of the screen signature. Outside a
  duel the signature now leaves those bytes out. Confirmed (the run then went on).
- The save a recording run writes is not always the save of its last SAVE: a run that
  ends inside a story duel leaves other flash bytes (likely the "duel in progress"
  record, text 558). The chain's saves are therefore made by replaying each script to
  its end frame, which stops after a SAVE.

### Deck strategy (as built)

`plan_deck` (src/bot/deck.cpp): the 40 characters with the highest BP + 30 x SP (+50
for a passive ● ability), every copy owned, then up to 10 of the action/reaction cards
the duel code plays, ranked (くにうみのホコ, しゅりゅうだん, きあいだ!, えんごしゃげき,
ロボットパンチ, かくせい, バカンス, ショータイム, いのり, せいえん, まねきネコ, ファイト!,
しっかりせんか, でんこうせっか, えんごこうげき), then fill. Rebuilt after every duel won,
shop exchange and trade. The collection came from free battles (3 cards per win) and the
shop/trade machine: 58 cards at the first rooftop loss, 125 at the rooftop win, 133 at
CLUB VANGUARD. ■ abilities and list-choice action cards are still not played; the bot
only closes the lists such cards and abilities open (B/DOWN/A cycle).

## 2026-11-22 (wave 6): ゼット, support hints, the debug menu

Tools (`work/bot6/`, git-ignored): `run.sh` (one bot run from a copy of a save), the
linear disassembly `work/data-dasm/linear.txt`, `--bot watch:brief` (now also prints the
scene number 0x4FE6), `dumpfrom/dumpto/dumppath`. Build dirs `work/build-bot6`,
`work/build-bot6-recomp`.

### ゼット beaten (`bot_zett`)

- From `place14_1.sav` (the save `bot_trade` writes) the wave-5 bot, seed 61, beat ゼット
  (opponent 21, 3000 HP each) at the first try: frame 35,552, 25 turns, HP 2100 to 0. The
  duel is in CF SCHOOL's 理事長室 (rooms menu 6201 item 1, the duel starts at 5,023), not at
  MUランド. Then deck rebuilt (44,385), saved (44,528) and place 9 opens (44,604). Seeds 62
  and 63 lost to him 2 and 3 times in 400,000 frames. Method: `work/bot6/w/base6{1,2,3}.log`.
  Confirmed.
- `tests/inputs/bot_zett.txt` is seed 61's recording cut at 44,700; replayed from a copy of
  `place14_1.sav` it reports the same win at 35,552 and writes `work/bot/zett1.sav`.
  Confirmed (replay with `--bot story:after=999999999`).

### Opponent 12 (place 9)

- After ゼット the next story duel is opponent 12 at place 9 (3000 HP each, characters of
  600-1500 BP: 161 リュウ 1000, 235 ぜろごうき 1500, 246, 254). Lost by every bot run so
  far: base61 4 times (83,319 ... 658,906), z71-z74 8 times, c81-c86 6 times. Confirmed
  (logs).
- What loses: the deck (best 40 of 226 owned copies) is 500-800 BP characters; our counters
  die to 800-1000 attackers, and SP piles up unused (12-23 SP by turn 9-13 in m95) because
  the action/reaction rules only fire in narrow cases. Likely.
- Tried and dropped: making the weakest ready character attack when the field is full and
  the hand holds a stronger one (frees its slot). 0 of 6 won and the duels got shorter
  (16-27 turns instead of 20-65). Reverted. Confirmed (c81-c86).
- Now: ロボットパンチ (387) is played on an attacker whenever its 300 damage lets one of our
  counters beat an attacker none of them beats now; えんごしゃげき (329) on the single blocker
  that stops our strongest ready attacker when 300 damage brings it below that attacker.
  Unit test `bot_reaction`.

### Free battle opponents (`freeup=N`)

- All 41 free battles of base61 were against opponent 1 (ハルナ): the bot took the cursor's
  default. The opponent list wraps: UP from the first entry goes to the last opponents met.
  `freeup=1` pressed UP once: cursor (child task +0x38) 14 = opponent 7 (3000 HP); twice:
  12 = opponent 6; four times: 8 = opponent 4. The cursor stays where it was for the next
  free battle, so `freeup=1` walks through the list. Confirmed (`work/bot6/w/fu*.log`).

### Club room menus with the prompt in the middle

- Text 5031 (ハルナと対戦 / ゼットと対戦 / prompt / 用はない) has its prompt item (x = 0) third;
  `read_menu_items` stopped there, so the bot saw 2 items and "leave" became ゼットと対戦,
  then declined Zett's practice prompt 5050 and came back, forever (`work/bot6/w/h2.log`,
  frames 334-700). `read_menu_record` reads the record's item count (0x4168); for the revisit
  talks 5000-6199 "leave" is now the last item that is not a prompt. Confirmed (unit test
  `bot_menu_nav`, run h2 vs later runs).

### Support hints (texts 3200-3520)

- Who shows them: the story opcode at 0x20E38F pushes text 3200 ("「{card:name}」か…") and
  then 3200 + (0x424A), the card the player chose (two calls of 0x206842). (0x424A) is set
  at 0x2087B8 from (0x422D) when the story sub-screen of kind 5 (0x4275 = 5, started by the
  opcode at 0x20E3B9) ends with a card (0x422C != 0xFF). Method: disassembly
  (`linear.txt` 0x20E38F-0x20E3C2, 0x208764-0x2087BC). Confirmed by code; not seen running.
- Where: Zett in the CF SCHOOL club room. The club room script at 0x288DB5 shows 5030, then
  `06 64 80` (opcode 06: jump when story flag 100 is set; flag n = bit n & 7 of byte
  0x5A64 + n / 8, handler 0x20D68C) to text 5035 (ハルナと対戦 / ゼットと対戦 / 援護のヒント /
  用はない), else 5031 (no hint item). Zett's hint talk is 5090 (たのむ / やだね), 5091 "よし、
  じゃぁカードを出してみな。", the card choice, the hint, 5093 (まだ、知りたいのがあるか? ある /
  ない), 5095 at the end; 5094 when no card has a "?" support. Method: ROM bytes at
  0x288D60-0x288E20, the story opcode table at 0x20D50B (u16 offsets). Confirmed (bytes);
  the flag reading is likely.
- Reach: before ゼット the club room offers 5001 (ハルナと練習) only; after ゼット 5031
  (zett1.sav, every run). Flag 100 is not set by a `58 01 64 00` (set flag) anywhere in the
  ROM; it is likely a duel's win flag (the duel end sets the flag in the duel task +0x3A,
  code 0x210364, taken from the story's duel opcode). Which duel was not found. Likely.
- Bot (`hints=1`): CF SCHOOL first while hints are wanted, the club room only, 5035 item 2,
  5090 たのむ, the card list (a guess, never reached: DOWN then A), 5093 ある until no new
  card comes four times. A club room without the hint item (5001, 5031) stops asking until
  the next duel won.
- One hint per character card; the list most likely offers only owned cards, so at most the
  owned characters' hints can be measured; the rest would keep the kind default.

### Yes/no prompt labels (code.206199, code.2061A7)

- These are drawn on every yes/no prompt (the name entry confirmation, saves, the shop), but
  not through draw_text: 0x206163/0x206173 pick the label (0x412A != 0: the second layout)
  and the loop at 0x206178 writes each byte with 0x2459CC. cf2-l10n-probe hooks only the
  text routines, so it never records them; measuring them needs a probe hook at 0x206178
  (tools/l10n, not the bot's files). Method: disassembly 0x206119-0x206191. Confirmed.

### Debug menu ("ISHIBASHI TEST")

- The 24 debug labels (table 0x242EF8: NORMAL, VERSUS, MACHINE1, ...) are drawn by the RATE
  item (0x242D7A, label at 0x242E3D) of the "ISHIBASHI TEST" menu (items RATE, PRINT1, BGM,
  SE, VOICE, VS DEMO, VS CARD, LASTER, EXIT; handlers at 0x242CC3), which is scene 5 (scene
  start table 0x204B5D: 0x204D50 starts task 0x242BDC). Scene 4 (0x204D29, task 0x242AD8)
  is a card picture viewer (number 1-300 at 0x4C00).
- Scenes change by exit codes: 0x20494D sets scene = table[scene][(0x4FE7)] (table 0x204A65,
  rows of scene numbers; 0x20490B uses 0x204982 for a direct start). Scene 2 (task 0x24057F)
  is a 5-item scene select: A gives exit cursor + 1 -> scenes 3-7 (5 = ISHIBASHI TEST),
  B exit 0 -> scene 1 (title).
- Ways into scene 2: the title (scene 1) with exit 2 or 3. The title's exit is its cursor
  (+0x30), set only from its NEW GAME / CONTINUE child (0x25012E writes 0 or 1, B writes
  FF), so normal play never gives 2 or 3. The only exit-3 writer found next to a scene
  start is 0x23CAA7, taken when input bit 7 (0x4FDB bit 7, code 0x200905) is newly pressed;
  the NGPC pad has 7 buttons (bit 7 is not a button, `src/ngpc/machine.h` Pad) and no
  pointer to that code was found. So the debug menu is **not reachable by input** in this
  build. Method: disassembly of 0x204917-0x20497F, 0x24057F-0x24062B, 0x24FC34-0x24FEE0,
  0x250174-0x2501EF, 0x23CA77-0x23CAAC; scene numbers seen by `watch:brief` on story_duel
  (scene 1 title at frame 3, 10 at 310, 16 at 321, 21 at 1,122). Likely (no input path
  found; a path through some other scene's exit code was not ruled out for every scene).

### Kido's want list (text 560)

- The want list is the shop task waiting at 0x20F3DC (B 0x20F4A7 leaves, A 0x20F4AA takes
  the cursor's card through 0x210053, OPTION 0x20F4D5). Record: +0x32 row (+0x34 rows,
  moved by 0x20C1D9), +0x33 page (+0x35 pages, 0x20C1D2), +0x38 u16 pointer to the page's
  cards (0x5ABC + 8 x page, set at 0x20F434), card = u16 at pointer + 2 x row (0x210053).
  The task waiting at 0x24BDEC/0x24BE59 that follows is the give list's set-up (texts 566
  rarity label, 567), not the want list. Method: `--bot watch:brief` over bot_trade
  11,350-11,640, disassembly. Confirmed.
- The bot used to take the first card (the dialogue A). It now reads every page and takes
  the strongest D or C character (an exchange costs three cards of the same or a higher
  rarity). Run wl from zett1.sav: stock 83 バイス (D 400), 253 ルージュ (D 200), 295 エッジ (C
  500), 417 すけっと (RE): took 295 (5,033), exchange done (5,278). The stock is small and
  weak here, so this is no route to strong cards. Confirmed (`work/bot6/w/wl.log`).

### ■ abilities (battle menu のうりょく)

- Owned characters with a ■ ability at zett1.sav (deck-make log): 3 4 28 30 43 45 53 68
  74 101 116 149 158 194 200 201 261 266 271 310. Each ■ effect number belongs to one card
  (record +0x22, kind 1 at +0x23), so a ■ ability needs its own rule.
- Added: `choose_ability` for the effects that hit one opponent character: 1 もえろ!しんご
  (card 74, owned: 300 damage to itself and the target, used when it KOs the target and
  survives), 2 らいこうけん (500), 3 Sダイナマイト (card 233, KO both, used on a target 300+
  BP stronger). Battle menu item 4, then text 1021 (the field cursor on the user), then the
  game's yes/no and target screens through the existing rules; 1020 counts as a refusal.
  `deck_value` gives these +300 so card 74 is put in the deck. Unit test `bot_ability`.
  Not yet seen running (a81-a83: no turn met the condition). Guess for the flow after 1021.

### Results of the wave (time box reached)

- Furthest point: `bot_zett` (ゼット won at 35,552; frame 35,600 shows ゼット in 理事長室
  "思ったより、やるじゃ", 35,735 ハルナ; place 9 opens at 44,604; frames 44,630-44,690 the town
  map with ALBUM 149/424). Viewed: `work/bot6/furthest.png` from the bot_zett scan samples.
- Opponent 12 (place 9): **0 won, about 50 lost** over the runs base61 (4), z71-z74 (8),
  c81-c86 (6), m91-m95 (6), r81-r84 (4), a81-a83 (3), n101-n106 (43 in 1,065,000 frames
  each, with 14-22 free battle wins each between losses). Free battles in those runs: about
  150 won, 10 lost. Confirmed (logs).
- New scripts: `bot_zett` (from place14_1.sav, writes work/bot/zett1.sav; replay save
  identical: `cmp`), `bot_fresh_grind` (fresh cart, 163,000 frames, cf2-verify LOCKSTEP OK).
- Measurement (`tools/l10n/probe_all.sh`, 18 scripts, then `tools/l10n/export.py`): measured
  1,525 -> 1,539 (story +9, card names +3, card ability +1, card text +1), kind default
  2,010 -> 1,996, never drawn 347 -> 347 (321 support hints, 24 debug labels, 2 prompt
  labels). `work/bot6/ja_before.json` / `ja_after.json`, `tools/bot/layout_counts.py`.
- Coverage (`tools/coverage_diff.py`, all scripts before vs. plus bot_zett and
  bot_fresh_grind): functions 1,961 -> 1,963 of 3,589 (54.6% -> 54.7%), decoded instruction
  bytes 141,947 -> 142,140 of 286,688 (49.5% -> 49.6%). `config/runtime_functions.txt`
  475 -> 729 entries (all 475 kept): 253 come from the wave-5 bot scripts the committed
  file predates, 1 from the new scripts.

### Open issues (wave 6)

- Opponent 12 needs a stronger deck: the collection grows by 3 weak cards per free battle;
  Kido's stock at this point is weak; the trade machine recipes in text 5094 (つくし: 2 kinds
  of C x2; ギース&ベガ: 4 kinds of C x1; グランドマスター: 8 of one D) are not used by the bot.
- Support hints need story flag 100 (not reached); the hint card list handler is a guess.
- The ■ ability flow after text 1021 is not yet seen running.
- The two prompt labels need a probe hook at 0x206178 (tools/l10n owner).
- A free battle lost is replayed at once; the bot cannot leave it (freemin avoids the
  strongest list positions).
