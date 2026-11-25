# English picture pack (work/gfx/en) - working notes

The generator is committed as `tools/gfx/lang/make_en_pack.py`, and the pack it builds is
committed as `lang/gfx/en/` (user decision, 2026-11-24; "`pack/`" below means that folder).
Its inputs and working files (exports, edited pictures, reports) stay in `work/gfx/en/`; the
paths below written as `work/gfx/en/make_en_pack.py` refer to its earlier working copy. Fonts used for the lettering: third_party/cf2mono8 (OFL),
third_party/cf2hi16 (OFL), and glyph tables written for this pack (font57.py 5x7 capitals,
TINY 3x5 in make_en_pack.py). No fan translation used; English wording is our own reading of
the Japanese lettering plus the glossary (work/l10n/en/glossary.md).

## Files

- `make_en_pack.py` - the generator (SPEC table: item -> English lines, font, style, area).
  `python3 work/gfx/en/make_en_pack.py` re-exports nothing; it reads `export/` and writes
  `src/<id>/` (edited PNGs, template, preview.png = what the screen will show), runs
  tools/gfx/pack.py into `pack/`, then adds the extra items described below.
- `export/` - `tools/gfx/export_text_graphics.py --out work/gfx/en/export` (189 items).
- `pack/pack.json` - the pack (cf2-gfx/1). Referenced from work/l10n/en.json
  (`"graphics": ["../gfx/en/pack"]`; original kept as `en.json.orig`, strings unchanged).
- `keys.txt` (tools/l10n/leftover_keys.py on export/), `keys_en.txt` (filter_keys.py: an item's
  picture key counts only where its cell held lettering; plus the ROM-bubble lettering keys).
- `run_done.sh` - detector runs (every tests/inputs script + 2 bot runs) with en.json.
- `shots.py` - every replaced item on its sample screen, with and without the pack
  (`shots/sheet_NN.png`).

## How the pack is made (milestone 1, 13:30)

Per item: erase the Japanese inside a text area (row background by x parity, a fixed fill
colour, or a reference column), draw English, map each pixel to the nearest colour of its
cell's palette, restore locked cells. Beyond pack.py's own rules:
- A tile repeated inside an item (button body, bubble edge) gets one picture in pack.py; where
  the copies need different pictures and the cells have known map cells, extra items
  `<id>#n` name the tile by position only (same required keys, so they are active together;
  the base item's tile drops those cells).
- One-colour tiles at known map cells (white bubble inside, transparent tutorial bar) carry
  ink through the same position-keyed extras (pack.py would refuse them as locked).
- A town map place label and its story background label share tiles (groups.py): the
  background item copies the town label's tiles.
- `title.logo#spr`: the katakana's light-blue shading is drawn by 9 sprites over the planes
  (bot_shop frame 60, slots 312, 320-323, 326-329); they are blanked while the logo shows.
- `rombubble.N`: help bubbles no inventory sample covers, drawn from their ROM tiles (12x4
  tiles, 0x300 apart from 0x0CF1D9): N = 3 (terminal shops; the inventory's bubble.3 is a
  16-px slice of it), 11 give a card, 12 receive a card, 13 shop trade, 14 trade machine,
  15 CAPCOM VS. SNK 2 link, 16 dowsing, 17 not enough cards, 18 no ESP card. Unique tiles are
  solo; shared kana tiles are gated by the bubble's own keys (75%).

## Milestone 2 (13:50): detector runs, loading lag, hi-res

- `min_tiles`: per item max(50% of its keys, 1 + the most keys any item of another group
  shares with it), so a label never activates from another label's tiles (CFスクール vs
  CFスクール屋上 share 8 of 16 keys). Place-label lettering tiles stored only in the label
  sprite set and the background tile sets and used by one group are made solo (234 tiles):
  the 2-frame "loading" hits of town.place_lab / town.place_vanguard / park / church / muland
  in r1/r2 are gone (r3: bot_zett, bot_vanguard 0 frames).
- Hi-res (`--hires`, on by default in the final build): cf2-gfx/2, S = 4, 98 items get 2-bit
  index art strips drawn with cf2hi16 (2 art px per font px): buttons, bubbles, tutorial
  steps, place labels, the ROM bubbles. Where the hi-res font has room the label uses the
  full name (`ROOSTER CHURCH`, `CF SCHOOL ROOF`); a wording is only used when its pixels stay
  in cells the pack replaces (checked; the tutorial STEP 4/5 full names did not fit).
  `cf2 --lang work/l10n/en.json --scale 4` draws the art (cf2 merges the art of a language's
  graphics packs); `cf2-hires-check` needs `--hires work/gfx/en/pack` as well (it loads only
  the language's "hires" key), see hires_shots.sh.

## Milestone 3 (14:00): fixes found on the real screens

- Battle-menu buttons showed broken letters after the cursor had passed (glossary_options
  790-830 under en.json, viewed `tmp/gl.png`): button body tiles several buttons use were
  hash-keyed in three items with different letters, and the first active item won. Every
  tile two items replace differently is now keyed by position where its map cells are known
  (103 tiles; viewed fixed `tmp/gl2.png`). The place labels keep hash keys (one label is
  shown at a time and min_tiles keeps the others inactive).
- Title: the katakana's shading sprites blanked (`title.logo#spr`), text kept left of the 2.
- `bg.1#poster`: the Card Club wall poster カード部 (ROM tiles 0x10A6DD/ED/FD, solo) -> CLUB.
- bg.8 / bg.11: label offset fixed (the label sits at x 8 there too).
- The detector run r4 mixed pack versions (the pack was rebuilt while queued jobs started);
  r5 is the run of record (pack frozen as `pack.final-r5.json` while it ran), r6 re-checks
  the bg.8/bg.11 scripts after that last fix.

## Abbreviations / changed wording (fit)

- town/bg label ルースター教会 -> `ROOSTER CH.` (Rooster Church; 48 px of label)
- CFスクール屋上 -> `CF ROOFTOP` (CF School Rooftop)
- 理事長室 -> `PRINCIPAL` (glossary menu label)
- CP号 -> `THE CP`; ヴァンガード -> `VANGUARD`; ジョイジョイ -> `JOY JOY` (two identical halves:
  the label's tiles repeat, so the two words sit 24 px apart)
- town map sign ロストワールド (22 x 5 px) -> `LOST W`
- tutorial STEP 4 攻撃と応戦 -> `ATK/COUNTER`; STEP 5 合体攻撃 -> `UNITED ATK`; STEP 7
  勝負の決定 -> `WHO WINS?`; STEP 3 手札の使用 -> `USING THE HAND`; STEP 1 -> `BUILD A DECK`
- 通信エキシビジョン -> `LINK EXHIBITION`, 通信デスマッチ -> `LINK DEATHMATCH` (small font on
  all battle-menu buttons so the five match); カードをもらう -> `GET A CARD`
- 先攻 / 後攻 kanji above 1st/2nd.Attack -> `FIRST` / `SECOND`
- rom.win_lose (ROM only) -> `WIN` / `LOSE`; font.dash ー -> a 4-px dash

## Not changed

- menu.main / menu.battle / menu.deck_work ("mixed"): no Japanese visible on the exported
  backgrounds (the small Japanese buttons are covered by the big buttons); left as is.
- bg.14 (VS.Corp. label, English already).

## Final results (14:25)

Pack: `work/gfx/en/pack/` (cf2-gfx/2: 117 items = 75 inventory items + 31 position-keyed
`#n` splits + `title.logo#spr` + `bg.1#poster` + 9 `rombubble.N`; 1,677 tiles; 98 items with
S = 4 hi-res art). Coverage: 76 of the 80 ja/mixed inventory items are redrawn (bubble.3 via
rombubble.3); menu.main/battle/deck_work and bg.14 show no Japanese (left as they are).

Detector (r5 = every tests/inputs script + bot-fresh 200,000 + bot-zett 45,000 frames; r6 =
the bg.8/bg.11 scripts after the last fix): no picture item shows original Japanese in any
run. Remaining hits are not Japanese lettering: the 、-shaped duel hit-effect tile (bot-fresh
70, bot-zett 50, bot_opp12 44, bot_trade7 10 frames; viewed r2/bot-fresh/j_022572.png),
bg.14 in bot_opp12 (164 frames; VS.Corp. label + VS.E sign, English art whose keys the
inventory lists as "mixed"; viewed r4/bot_opp12/j_026880.png), and the player name typed in
kana in the old saves (RAM string リクトああ, by design). Reports: done/r5.txt, done/r6.txt,
drift check done/r5_step.txt (bot_trade7 and bot_zett drift under English timing; the
other scripts reach the same picture items as the Japanese-timed sync runs, apart from items
the pseudo pack activated through shared tiles).

Open: deck-work and battle-menu text is our wording only for the bubbles; town label
"ROOSTER CH." / sign "LOST W" are abbreviations (hi-res shows ROOSTER CHURCH); the title's
"I" of EDITION is partly drawn by the katakana layer at frame 20 (fade-in), fine from ~60.
