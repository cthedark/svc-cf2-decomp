# story1.json notes (text.3553-3943, kind story, 2026-11-24)

220 keys: every id in the range with Japanese text (the other 171 ids are empty or absent
in ja.json). Source: `work/l10n/en/work/story1_en.txt` (one screen row per line, `--` =
next page); `python3 work/l10n/en/work/build_story1.py` (from the repo root) writes
`story1.json` and checks it. Covers: Haruna's practice duel lines, the prologue (Robo
Mantle's theft, waking up, the CF School intro, Rip's briefing), deck choice and tutorial
lead-in, Joyful Park (Fuwa), Rip's duel, Joy Joy (Kido), the Rooftop (Torao, Aso, Dogo),
Club Vanguard (Shin, Kei), back at Rip's, Lost World (Fou, the Trade Machine).

Checks:
- `tools/l10n/check.py work/l10n/en/story1.json`: 0 errors, 0 warnings.
- `merge_packs.py` with core.json: 1161 strings, 0 override warnings, the same 2 core
  warnings (text.896/898) only.
- Page layout kept by hand: every page has at most 3 rows and every row fits 18 tiles,
  so the engine never word-wraps a row and the pages split where the Japanese ones do.
  `{name:player}` is budgeted at 5 tiles (a 5-letter name in the game's font). Blank rows
  pad short pages as the source does. Speaker tags stay at page starts, in source order.
  There is an even number of characters before each `{name:player}` on its row.
- Screenshots of tests/inputs/story_duel (frames 0-9000, every 60) with core + story1:
  `work/l10n/en/shots/story1/sheet00-04.png`. The prologue, school intro, Rip's
  briefing and deck choice pages draw as intended. The merged test pack is
  `work/l10n/en/work/story1-merged.json` (scratch).

Decisions:
- Haruna's センパイ attached to the name is `{name:player}-senpai`; alone it is "Senpai".
  With a 5-letter name (the script's "RikuA") the name takes 3 tiles, so there is a
  half-tile gap before "-senpai" and before a following comma. The tile-aligned insert
  causes this and the text cannot avoid it.
- 先生 (Rip speaking about herself) = "your teacher"; others say "Ms. Rip".
- Robo Mantle (speaker 30 "?????", text.3600): ...ロボ = "Beep!".
- Neo Mantle has no pronoun in narration ("Neo Mantle just walks off after a win"),
  and Haruna's ネオマントさん is plain "Neo Mantle". Who wears the mask is not known in
  this part, so I avoided a gendered pronoun. In Kido's and Torao's lines the person is
  "'em".
- Fuwa says "This humble ninja" / "this one", "thou", "thy", "nay", "'twas".
  The hero's line in text.3862 ("Keeping quiet when accused would shame a man!") repeats
  Fuwa's text.3683 on purpose, because the Japanese does the same, and Haruna's text.3863
  comments on it.
- 三バカトリオ = "Three Stooges"; 激突三人組 = "Clash Trio"; へっぽコ = "lame-o".
  Torao gets CAPS words and "ya"; Dogo's でゲス = ", eh"; his laugh ゲシシシ =
  "Geh-heh-heh-heh-heh!". Aso is clipped and quiet. Kei says "ya know", "'bout", "fer".
  Fou says "yes" / "yes yes!" and uses short, simple sentences. I avoided broken grammar.
- イジゲンデッキ (Dogo) = "Other-Dimension Deck".
- ダダダダ… (text.3634, 3704: people running) = "*dash dash dash dash dash*".
- Hits: (げし!!) = (WHAM!!), (ゲベシ!!!) = (SMACK!!!), (ゲブシィ!!!!) = (WHACK!!!!);
  Shin's gun (チャキッ!) = (Click!).
- 「BATTLE　POINT」 (the map's picture text) = "BATTLE POINT".
- Buttons: "B Button", "Option Button".

Puns / things not kept:
- Kido's 「ゲーマント」 (text.3737) mangles "Neo Mantle". I made it "Game Mantle". The
  joke is just that Kido gets the name wrong.
- 「かぁどふぁいたぁ」 (Fuwa says the loanword clumsily, in hiragana) = "caaard fighterrr".
- けっぱりましょぉ (dialect for "let's do our best") is plain "Let's give it our all~!".

Unsure:
- text.3557: …ボッシュウされたのに なんでカードもってるんだ? I translated it as "Didn't they
  confiscate your cards? How do you still have some?" The scene does not say whose cards
  were confiscated.
- text.3632: 勝てば、そのままさり… 負けるとカードを残してさっていく. I read it as Neo Mantle
  winning and Neo Mantle losing.
- text.3698 うむ。やっと買ったでゴザル: "At long last, this one bought a new one" (his new
  hood). The kanji could be a typo for 勝った ("finally won"), but he has just lost, so
  I used 買った.

Proposed (not in the glossary):
- シルフィー = **Sylphie** (Lost World's "charismatic clerk", text.3920/3921).
- フォウ・ゴットン = **Fou Gotton** (Fou's full name, text.3923).
- ロストワールド is a toy store: "the toy store \"Lost World\"".
- VS.NET (text.3942) kept as "VS.NET".
- 激突三人組 = "Clash Trio"; 三バカトリオ = "Three Stooges".
- イジゲンデッキ = "Other-Dimension Deck" (Dogo's deck; may come back later in the story).
- BATTLE POINT (map marker) kept in capitals.
