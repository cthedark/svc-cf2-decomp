# story1.json notes (Korean, text.3553-3943, kind story, 2026-11-24)

220 keys: every id in the range with Japanese text (the other 171 ids are empty or absent in
ja.json). Translated from `work/l10n/ja.json`; the English part was read for context only.
Source: `work/l10n/ko/work/story1_ko.txt` (one screen row per line, `--` = next page);
`python3 work/l10n/ko/work/build_story1.py` (repo root) writes `story1.json` and checks it.

## Checks

- `build_story1.py`: no problems. Every page has at most 3 rows and every row fits 18 tiles
  (widest 17), with `{name:player}` budgeted at 5 tiles (a kana name from an old save), so the
  engine never word-wraps a row and pages split where the Japanese ones do. Speaker tags stay
  at page starts in source order; the `{name:player}` count matches the source per key; no
  Japanese characters left; every character is in CF2 Mono 8. No row has a half-tile gap
  before the name (an even count of half-tile characters precedes each insert).
- `tools/l10n/check.py work/l10n/ko/story1.json`: 0 errors, 0 warnings.
- `merge_packs.py work/l10n/ko/work/story1-merged.json core.json story1.json`: 1161 strings,
  0 override warnings, only the 2 known core warnings (text.896/898).
- Screenshots: tests/inputs/story_duel frames 0-9000 every 60 with the merged pack,
  `work/l10n/ko/shots/story1/` (sheets `sheet_a`-`sheet_e.png`). The prologue (Robo Mantle,
  the dream), wake-up, school intro narration, Rip's briefing, Haruna's plans, deck choice
  and tutorial lead-in all draw as intended. The player shows as 리쿠ㄱ (input-script
  artifact, as noted in core.notes.md). Later scenes are not reached by that script.

## Decisions

- Particles after `{name:player}` avoided everywhere: `{name:player} 선배`, `{name:player} 군`,
  `{name:player}의`, `{name:player}하고`, `{name:player}, 그리고`, `{name:player} 너도냐`.
  No `(이)가`-style forms. Text.3620 was reworded (`중학생인` moved to row 1) so no space sits
  right before the name.
- Hero: 반말 to Haruna, Kido, the trio, Shin/Kei; 존댓말 to Rip (glossary). With Fuwa he is
  rude 반말 while accusing him and switches to 해요체 for the apology (text.3699); with Fou
  (adult stranger) 해요체.
- Haruna calls Neo Mantle `네오망토 씨` (ネオマントさん), Fuwa `후와 씨`, Kido `키도 씨`, Aso
  `아소 씨`, Dogo `도고 군`. Her teasing トラヲちゃん has no Korean ~짱 (glossary rule):
  `토라오요~?`, `토~라~오~야~!` (text.3760), `토라오는` (text.3837). The tease is weaker.
- Rip: soft 반말 (`~렴`, `~란다`, `~니?`), self 선생님, keeps her habit of ending lines with
  `?`; `나` in text.3910 where the Japanese has 私.
- Robo Mantle (speaker 30, text.3600): `~로보!`. Fuwa: 하오체 + 소인, `무슨 일이오?`,
  `~하오/~소/~시오`; text.3680 drops to `무슨 소리냐, 애송이?` like the Japanese drops ござる.
- The hero's text.3862 (`의심을 받고 잠자코 있는 건 사내의 수치지`) echoes Fuwa's text.3683 on
  purpose, as in the Japanese; Haruna's text.3863 comments on it.
- Torao: rough 반말, `허접` for へっぽコ, `배~짱` (text.3828). Aso: short, flat 반말. Dogo:
  습죠체 (`~습죠/~입죠/~십죠`), `두목` for オヤビン, laugh `게시시시시!`, shock `게비잉~!`.
  Shin: `이 몸, "신" 님께서`, `셔~럽!`. Kei: light 경상도 (`내는`, `야는`, `여서`, `~데이`,
  `아이가`, `기라`, `없겠제`, `그라믄`), one or two dialect marks per page. Fou: `~해` tic at
  most once per row, some rows plain to keep it light.
- 三バカトリオ = `바보 트리오`; 激突三人組 = `격돌 삼인조`; コウハ = `경파`.
- イジゲンデッキ = `이차원 덱` (Dogo's deck).
- ギッタンギッタンのグッチャグチャ (Kido text.3743, Torao text.3794) = `떡이 되도록 흠씬 두들겨`
  in both places.
- Hits: (げし!!) `(퍽!!)`, (ゲベシ!!!) `(빠악!!!)`, (ゲブシィ!!!!) `(콰직!!!!)`; Shin's gun
  (チャキッ!) `(철컥!)`; running ダダダ… `다다다다다다다다다다다...`; かくかくしかじか
  `이러쿵저러쿵...`; ムッカー `빠직~!`.
- 「BATTLE　POINT」 kept as `"BATTLE POINT"` (map picture text; change it if the picture pack
  translates the marker).
- Buttons: `B버튼`, `옵션 버튼`; アニメ = `애니메이션`.
- 残念賞 = `아차상`; タナボタ = `"호박이 넝쿨째"`; ゴホウビ = `상`.

## Puns / things not kept

- Kido's ゲーマント (text.3737, mangling ネオマント) = `"게망토"`. The joke that he gets the
  name wrong is kept.
- Fuwa's hiragana 「かぁどふぁいたぁ」 = `"카아드 화이타"` (clumsy old-fashioned loanword).
- ちぎってはなげ = `잡히는 대로 내던지고, 또 내던지고` (the idiom, not the literal "tear and throw").
- けっぱりましょぉ (dialect) = plain `아자아자 힘내요~!`; the dialect flavour is lost.
- Fou's mispronunciations (どういたましてアル, だたヨ, つながてる) are not imitated; his `~해`
  tic carries the voice. `트레이드머신도 있다 해!` keeps the アル ("there is") wordplay.
- このこのぉ (text.3723, teasing nudge) = `역시 최고~!`.

## Unsure

- text.3557 …ボッシュウされたのに: `몰수당했다면서` leaves whose cards were confiscated open,
  as the Japanese does.
- text.3632: read as Neo Mantle leaving after a win and leaving cards behind after a loss.
- text.3698 やっと買った: `드디어 새로 샀소.` (his new hood; read 買った, not 勝った, as the
  English worker did).
- text.3684 なんでそんなこと知ってるんだ: who "knows" is unclear; kept vague
  (`근데 그런 걸 어떻게 아는 거야?`).

## Proposed (not in the glossary)

- シルフィー = **실피** (Lost World's charismatic clerk, text.3920/3921).
- フォウ・ゴットン = **포우 고톤** (Fou's full name, text.3923). Transliteration, user to check.
- ロストワールド is a toy store: `장난감 가게 "로스트 월드"`.
- VS.NET kept as `VS.NET`; VS.エンターテイメント社せい = `VS.엔터테인먼트사 제`.
- 三バカトリオ = `바보 트리오`; 激突三人組 = `격돌 삼인조`; イジゲンデッキ = `이차원 덱`.
- へっぽコ (Torao's word for the Card Club / hero) = `허접`.
- オヤビン (Dogo for Torao) = `두목`.
