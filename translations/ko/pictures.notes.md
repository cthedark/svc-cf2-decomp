# Korean picture pack (work/gfx/ko) - working notes

The generator is committed as `tools/gfx/lang/make_ko_pack.py`, and the pack it builds is
committed as `lang/gfx/ko/` (user decision, 2026-11-24; "`pack/`" below means that folder).
Its inputs and working files (exports, edited pictures, reports) stay in `work/gfx/ko/`; the
paths below written as `work/gfx/ko/make_ko_pack.py` refer to its earlier working copy. Lettering fonts: third_party/cf2mono8 (OFL, 7x7 Hangul at
native size), third_party/cf2hi16 (OFL, 16 px Hangul for the hi-res art and for the big
native lettering), TINY 3x5 capitals (copied from the English generator, Latin fallback
only). No fan translation used. Wording: work/l10n/ko/glossary.md where it has the term;
the help bubbles are translated from their own Japanese (read from the exported pictures,
`tmp/ja_bub.png`, and the ROM bubbles, `tmp/rombub.png`).

## Files

- `make_ko_pack.py`: the generator, copied from work/gfx/en/make_en_pack.py and adapted (the
  English generator is unchanged). `python3 work/gfx/ko/make_ko_pack.py` reads `export/`,
  writes `src/<id>/` (edited PNGs, template, preview.png), runs tools/gfx/pack.py into `pack/`,
  adds the extra items and the cf2-gfx/2 hi-res art (S = 4; on by default, `--no-hires`).
- `export/`: `tools/gfx/export_text_graphics.py --out work/gfx/ko/export` (189 items, the
  same pictures as work/gfx/en/export).
- `pack/pack.json`: the pack (cf2-gfx/2). `done/pack-r1`, `done/pack-r2`: frozen copies used
  by the detector runs (r2 = the final pack).
- `fontlib.py`, `groups.py`: copied from work/gfx/en.
- `keys.txt` (tools/l10n/leftover_keys.py on export/), `keys_ko.txt` (`filter_keys.py`, see
  "Detector"), `report.json`, `report_rom.json` (generator reports).
- `mk_sync.py [PACKDIR]`: detector languages `sync-ko.json` / `sync-ko-rom-names.json`
  (work/l10n/done-sync*.json with the synthetic picture pack swapped for ours) and
  `ko-gfx.json` (work/l10n/ko.json + our pack); `pics-only.json`: no strings, our pack.
- `run_done.sh OUT [SCRIPT...]`: detector over tests/inputs (sync text; the five fresh-cart
  scripts with the ROM name grid) plus two story-bot runs with ko-gfx.json.
- `where.sh`: cf2-gfx-shot with the pack over 14 scripts, `where/<script>.log` = where each
  item is shown. `shots.py [--run] [--pack DIR]`: contact sheets (below).
- Build dir: work/build-gfxko (cf2, cf2-gfx-scan, cf2-gfx-shot, cf2-hires-check,
  cf2-l10n-leftover, cf2-l10n-shot; source tree at 78d6d08).

## What changed from the English generator

- SPEC: Korean lines; cf2mono8 Hangul (`m8`, labels `m8n` with 2 px spaces) for every
  native item; no Latin 5x7 font.
- Big native lettering is cf2hi16 drawn 1:1 and stretched vertically (`stretch_to`): title
  `hi21b` (21 rows, bold, outline), 선공/후공 `hi15b` (15 rows, bold, sheared like the kanji).
- Buttons and tutorial steps: no drop shadow at native size (a 1 px shadow closes the gaps
  in 7x7 syllables such as 틀, 를, 결); the hi-res art keeps the original's shadow (`hstyle`).
- `~` in the pictures is a 5x3 wave of our own (cf2mono8's 3x2 hook read as a stray mark
  after 요).
- Labels: the rooftop label (CFスクール屋上, lettering from x 3 to x 60) is erased to the
  label body all town labels share (per-pixel mode of the 13 exported labels, white ink
  excluded inside the text area). The English pack's x 2/3 reference column holds ink on that
  label, so **its rooftop label keeps stripes of the Japanese** (work/gfx/en/src/
  town.place_rooftop/preview.png, viewed `tmp/en_roof.png`); the English generator is not
  mine to change.
- `fn_erase` / `native_text`: an item whose native lettering comes from a function (the town
  sign) can still get hi-res text on its erased picture. `hk`: font pixels per art pixel.
- Card Club poster (`bg.1#poster`): 카드부 from cf2mono8 syllables cut to 6 columns (the 7th
  only lengthens ㅡ), 7 px apart on the 20 px plate; plus S = 4 art (cf2hi16 카드부).

## Wording (native = hi-res unless noted)

| Item | Japanese | Korean | Source |
|---|---|---|---|
| btn.story / _lit | ストーリー | 스토리 | glossary (스토리 in system text) |
| btn.battle / _lit | バトル | 배틀 | glossary |
| btn.deck_work / _lit | デッキワーク | 덱 관리 | **proposed** (not in the glossary) |
| btn.save / _lit | セーブ | 세이브 | glossary |
| btn.free_battle / _lit | フリーバトル | 프리배틀 | glossary |
| btn.link_exhibition / _lit | 通信エキシビジョン | 통신 엑시비션 | glossary 통신 + 엑시비션 (매치) |
| btn.link_deathmatch / _lit | 通信デスマッチ | 통신 데스매치 | **proposed** |
| btn.tutorial / _lit | チュートリアル | 튜토리얼 | **proposed** |
| btn.glossary / _lit | 用語解説 | 용어 해설 | glossary 해설 (かいせつ) |
| btn.card_menu / _lit | カードメニュー | 카드메뉴 | glossary |
| btn.give_card / _lit | カードをあげる | 카드 주기 | **proposed** |
| btn.receive_card / _lit | カードをもらう | 카드 받기 | **proposed** |
| tut.step1-7 | デッキを組む / バトルスタート / 手札の使用 / 攻撃と応戦 / 合体攻撃 / REカード / 勝負の決定 | 덱 만들기 / 배틀 스타트 / 손패 사용 / 공격과 응전 / 합체공격 / RE카드 / 승부 결정 | glossary terms (덱 만들기, 손패, 공격, 응전, 합체공격, RE카드, 승부) |
| town/bg labels | CFスクール, ジョイフル公園, デュエルルーム, C.O.Fアジト, パワードラボ, MVランド, ルースター教会, CP号, ヴァンガード, ロストワールド, ジョイジョイ, CFスクール屋上 | CF스쿨, 조이풀 공원, 듀얼룸, C.O.F 아지트, 파워드 랩, MV랜드, 루스터 교회, CP호, 뱅가드, 로스트 월드, 조이 조이, CF스쿨 옥상 | glossary Places; 루스터 교회 **proposed** (the glossary has no church); 뱅가드 = the label's ヴァンガード (glossary 클럽 뱅가드) |
| bg.1, bg.2 | カード部, 理事長室 | 카드부, 이사장실 | glossary |
| duel.*_attack* | 先攻 / 後攻 | 선공 / 후공 | glossary |
| title.logo | カードファイターズ | 카드 파이터즈 | **proposed** (the 2 and EXPAND EDITION kept) |
| rom.win_lose | 勝ち / 負け (guess) | 승리 / 패배 | **proposed**; never seen on a screen |
| town.sign_shop | ロストワールド | native `LOST W`, hi-res 로스트월드 | see fallbacks |
| font.dash | ー | 4 px dash | as the English pack |

Help bubbles (main menu in the hero's casual voice for ぜ, battle menu in Haruna's drawn-out
해요체 for ですぅ/よぉ, deck work のよ as 있단다):

- 0 스토리를 진행하면서 / 카드배틀을 해 나가자! · 1 지금까지 싸운 상대나 / 통신 상대와 대전할 / 수 있어!
- 2 덱 편집이나 / 통신 상대와 카드를 / 주고받을 수 있어! · 4 지금 상태를 / 세이브할 수 있어!
- 5 하루나 일행과 마음껏 / 대전할 수 있어요~! / 봐주기 없어요~!
- 6 친구와 대전해요~! / 이긴 쪽이 카드를 / 1장 받을 수 있어요~!
- 7 지면 덱에서 카드를 / 1장 빼앗기고 말아요~! · 8 배틀 설명을 / 볼 수 있어요~! / 뭐든지 기본이 중요!
- 9 배틀에서 쓰는 / 용어 설명이에요~! / 글자투성이 (+_+!) · 10 덱을 만들거나 / 카드앨범을 볼 수 / 있단다.
- ROM 3 단말기로 숍 등을 / 이용할 수 있어! · 11 친구에게 카드를 줘요 / 6종류까지니까 / 조심해 줘요?
- 12 친구에게서 카드를 / 받을 수 있어 · 13 숍에서 카드를 / 교환할 수 있습니다. · 14 트레이드머신을 / 이용할 수 있습니다.
- 15 "CAPCOM VS. SNK 2" / (DC판)에 접속합니다. · 16 무선 유닛으로 / 다우징을 할 수 / 있습니다.
- 17 죄송해요~! 카드가 / 모자라요~! · 18 "ESP" AC카드가 / 없어서 이용할 수 / 없습니다.

ROM bubbles 11, 12, 17 were reworded so no ink falls in the white tiles every bubble shares
(first drafts lost 1, 1 and 7 pixels there; the generator reports 0 now).

## Fallbacks and limits (native size)

- **town.sign_shop**: the sign is 22 x 5 px; no Hangul fits 5 rows, so natively it reads
  `LOST W` (TINY 3x5, as English). The S = 4 art writes 로스트월드 with cf2hi16 at 1 art px
  per font px (11 of 20 art rows), so it is sharp at --scale 4 and resampled at 2.
- Everything else is Hangul natively, in cf2mono8's 7x7 syllables. Dense syllables (틀, 를,
  결, 월, 쿨) are cramped at 1x (배틀 can read as 배듵); the hi-res art is clean.
- 조이 조이: the label's tiles repeat, so the two words sit 24 px apart (as JOY JOY).
- 카드부 poster: 6-column syllables (ㅡ one pixel shorter).
- Latin kept where the glossary keeps it: CF스쿨, C.O.F, MV랜드, CP호, RE카드, "ESP", AC.
- Title: the native lettering is already cf2hi16 (1:1, stretched), so it has no separate
  hi-res art (the renderer upscales it); same for 선공/후공.
- Not changed: menu.main / menu.battle / menu.deck_work (no Japanese visible), bg.14
  (VS.Corp. label and VS.E sign, Latin; viewed `tmp/opp17_bg14.png`).

## Pack (final, 2026-11-24)

`pack/` (= `done/pack-r2`): cf2-gfx/2, 113 items = 75 inventory items + position-keyed `#n`
splits + `title.logo#spr` + `bg.1#poster` + 9 `rombubble.N`; 1,662 tiles; 105 items with
S = 4 art (buttons, bubbles, steps, place labels, the sign, the poster, the ROM bubbles).
Covers the 76 items the English pack covers (bubble.3 via rombubble.3), the 8 other ROM
help bubbles, the CLUB poster and the title katakana sprites. Generator: no item reports a
problem (`make.log`: no `!!` line).

Loads: `cf2-gfx-scan --gfx`, `cf2-gfx-shot --gfx` / `--lang`, `cf2-hires-check --gfx
--hires`; with work/l10n/ko.json (merged, `"graphics": ["../gfx/ko/pack"]`) at --scale 4
(`tmp/kojson4/f_000605_hires.png`, viewed). `"graphics": ["../../gfx/ko/pack"]` added to
work/l10n/ko/core.json by hand (only that line); `check.py` 0 errors, merge_packs 0 errors.
Note: `work/l10n/ko/work/build_core.py` rewrites core.json and drops the line unless run with
`--graphics`.

## Detector (leftover-Japanese)

- r1 (pack-r1): every tests/inputs script (32) with `sync-ko.json` (the five fresh-cart
  scripts with `sync-ko-rom-names.json`) + bot-fresh 200,000 and bot-zett 45,000 frames with
  `ko-gfx.json`; keys = `keys_ko.txt` (English filter: a picture key counts where the erase
  changed its cell, plus the ROM-bubble lettering keys). Report `done/r1.txt`.
  **No pack item shows original Japanese in any run.** The only "picture" line is bg.14 in
  bot_opp17 (888 frames, the Latin VS.Corp./VS.E art, viewed). Other hits are not pictures:
  the ROM kana name grid and the typed kana name (fresh-cart runs, by design), the 、
  hit-effect tile (bot_opp17 32, bot_opp18 30, bot_place8 20 frames), and in the two bot runs
  the story text still Japanese in ko.json at the time (941 strings merged then).
- r2 (final pack-r2, 13 menu / tutorial / town / story scripts): no picture hit (`done/r2.txt`).
- deck_work_lit with the deck save (done_test.sh runs it on a fresh cart, which never opens
  the deck-work menu; `done/r4`, `done/r5`): one "picture" hit, btn.give_card_lit at map
  cell 206 (screen 112,48), frames 1467-2056. Not Japanese on screen: the cell is the bottom
  stripe of the Give a card button (key 7fb8343ff81228b4, no lettering), viewed at 8x in
  Japanese vs Korean at 1650 and 1738 (`tmp/cell206.png`) and on j_001467.png. The English
  pack gives the same hit on the same cell (`done/r5en.txt`), so it is a key-list / detector
  artefact shared by both packs. `filter_keys.py --strict` (drops lettering keys whose tile
  has neither ink nor shade colour) does not remove it, because the stripe uses the ink
  colour. Open.
- Items no detector run activated: bg.15, town.place_duel_room, rom.win_lose, font.dash,
  rombubble.3/13-18 (no script reaches those screens; same as English).

## Contact sheets (`shots/`, all viewed)

`python3 work/gfx/ko/shots.py --run --pack work/gfx/ko/done/pack-r2`: 42 screens on their
real frames (inventory sample, else the where scan; sign: story_duel 46178; poster:
story_duel 1000), each row = native thumbnail, the changed region of Japanese x4 (nearest),
Korean pack native x4 (nearest), Korean pack at --scale 4 (cf2-hires-check, S = 4 art):
`sheet_00.png`-`sheet_09.png`. `preview_00.png`, `preview_01.png`: the items no screen
shows (bg.11 whose tiles stay loaded in later duels, bg.15, duel room label, font.dash,
rom.win_lose, ROM bubbles 3, 13-18) from the exports and the pack's own art.
Checked on them: all 24 buttons, 10 bubbles + ROM bubbles 11 and 12, 7 steps, 12 town
labels and 14 background labels, the sign, the poster, 선공/후공 (both copies), the title.

## Open

- Proposed glossary additions above (덱 관리, 통신 데스매치, 튜토리얼, 카드 주기/받기, 루스터
  교회, 배틀 스타트, 카드 파이터즈, 승리/패배). Story text naming the buttons (text.1503
  「カードメニュー」 of デッキワーク, text.3661 「フリーバトル」, ...) should use the same words.
- deck_work_lit give_card_lit detector artefact (above), shared with the English pack.
- English pack rooftop label stripes (above): fix by the same body-mode erase in
  make_en_pack.py if the owner wants it.
- Native 7x7 Hangul is cramped in a few syllables; the S = 4 art is the clean form.
