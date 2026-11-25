# core.json notes (Korean glossary worker, 2026-11-24)

`core.json` holds card names, ability names, speaker names, story menus, system text and
menus, battle menus, the yes/no labels, the small UI labels, the deck label format and the
pack's Hangul name entry grid. Generated from `work/l10n/ko/work/{cards_ko.py,strings_ko.py}`
by `work/l10n/ko/work/build_core.py`; `glossary.md` by `build_glossary.py` from
`glossary_head.md` (edit those, then rerun both from the repo root).

Counts: card_name 424, card_ability 220, speaker_name 32 (all non-empty sources), story_menu
41, system 188 of 191 non-empty, system_menu 5, battle_menu 24, prompt_label 2, ui_label 4,
ram_format 1: 941 keys. `check.py work/l10n/ko/core.json`: 0 errors, 2 warnings (text.896/898:
the hand menu's `{card:name}` item has 7 tiles before the next item and the insert is assumed
to be 8; the same warning as the English pack; every Korean card name is at most 7 tiles).
`merge_packs.py work/l10n/ko.json work/l10n/ko/core.json`: 0 errors, same 2 warnings.

Widths: every card name and ability name is at most 7 tiles in CF2 Mono 8
(`work/l10n/ko/work/widths.py 7` prints nothing).

## graphics

`"graphics": ["../../gfx/ko/pack"]` is **left out**. With it, the player program
(`work/build-v10r/cf2 --lang work/l10n/ko.json`) stops at start with
`cf2: cannot open work/l10n/../gfx/ko/pack` (src/gfx/pack.cpp `load_language_packs` fails on a
missing pack); `cf2-l10n-shot` ignores graphics and ran fine. Once the picture pack exists, run
`python3 work/l10n/ko/work/build_core.py --graphics` and merge again.

## Left untranslated on purpose

- text.220, text.221: only `{g:vs}` and `+`.
- text.222 `　たんか二　　　　　　{g:vs}　`: unclear what たんか二 is (also open in English).
- code.247A56: the game's kana grid; replaced by the pack's `name_entry` (한글 / ABC pages,
  compose hangul, END 끝, copied from lang/names-ko.json).
- debug.*: test menu labels.

## Decisions

- Japanese character names, as Korean releases use them (베가/바이슨/발로그, 고우키, 내쉬,
  록맨, 블루스, 가론, 자벨, 레이레이, 바레타 ...); Korean characters by their Korean names
  (김갑환, 장거한, 최번개, 김동환, 김재훈, 김수일).
- Same-name cards told apart: 제로 (KOF) / ZERO (Mega Man X), 마르코 / 마르코R, 크리스 /
  크리스R, 테리 / 테리보가드, 아테나 / 아사미야아테나, 롤짱 / 롤 (Roll Caskett), 록맨 / 록
  (Legends), 아키라 / 헬멧아키라, 카에데 / 각성카에데, 아카리/힘, 아카리/기, 가짜아카리 (Ponta),
  무쿠로 (Last Blade) / 무쿠로(W) (Warzard), 하오마루 / 노년하오마루. Two pairs share one Korean
  spelling, as in Korean releases: 가이 (#111 Buriki One Gai, #181 Final Fight Guy) and 유리
  (#22 Yuri Sakazaki, #194 Juli). The card number and picture tell them apart; open question.
- Terms: 덱, 더미 (山札), 손패, 버림패, 필드, 응전, 합체공격, 원호, 경직, 레어도, 능력.
- Speech levels and tics per character: see glossary.md (Story characters). Robo Mantle: `~로보!`.
  Nanako: `~와사!`. Fou: `~해!`. Kei: light 경상도. Fuwa: 하오체 + 소인.
- System text: 합니다체, `~해 주십시오`; the player is `{name:player}님`.
- Particles after inserts avoided by rewording (see glossary rules); no `(을)를`-style forms
  were needed in core.json.
- 女の子 = 소녀; 通信リクト = 리쿠(통신); default hero name 리쿠.

## Screenshots viewed (work/l10n/ko/shots/)

- story_duel (every 500 frames to 47302, and `hand/` every 60 frames 12400-16000): speaker
  labels, Haruna duel, battle menus (손패/조사/해설/공격/능력/종료), counter menu, 단독/2합체,
  examine menu (필드 캐릭터 / 내 버림패 / 상황 / 상대 버림패), the hand list (아사미야아테나 fits the
  8-tile row), the card data panel names (참참, 마르코, 진겐사이, 완탄, 마이), the card viewer
  (원호해 줄 캐릭터, 둔갑술), the OPTION MENU (카드메뉴 / 세이브 / 메인메뉴로 돌아가기).
- cards_screens (with deck_save.sav): CARD MENU (덱 만들기 / 사용 덱 / 카드앨범 / 덱 이름),
  deck list `SNK 덱` / `새로 만들기`, deck building list (목베기바사라 fits), button bar
  (결정 / 취소 / 해체), OPTION: 정렬, card album (합계), card viewer pages.
- name entry (cards_screens without a save, name_entry_hangul, glossary_options): the Hangul
  grid, page line `ABC ... 끝`, prompt 이름을 입력해 주십시오.
- Hi-res: `shots/hires/f_005250_hires.png` (cf2-hires-check, scale 4): 16-px Hangul in the card
  viewer is clean.

Nothing was cut, so no name was shortened after the screenshots. The player name shows as
`리쿠ㄱ` in these runs: the input scripts were recorded on the kana grid and press A once on
the first grid cell (the English pack shows `RikuA` the same way). Not a pack defect.

## For the other workers (seen in the screenshots, not my kinds)

- text.1004 (battle): the tutorial duel's command menu `てふだ しらべる かいせつ / こうげき
  のうりょく おわる` is still Japanese; use 손패 / 조사 / 해설 / 공격 / 능력 / 종료 at the same
  columns as text.1200.
- text.1180 / text.1290 (battle) `の手札`: the hand list title after the player's name: write
  `의 손패` (의 is safe after any name).
- battle text `{card:name}　登場!` -> `{card:name} 등장!`.

## Unsure (to check with the user)

Card names: 총슈/총레이 (12/13), 츠구미 (17), 타이잔 (56), 타카토 (112), 롭파이슨 (113),
토우마 (140), 준훈 (147, Jhun Hoon: Korean spelling?), 알&이븐 (239), 엘 (288), 반장 (299,
いいんちょう), 진겐사이 (70; 친겐사이?). Abilities: 구룡의 읽기 (9), 로진권 (12), 카사네아테 (30),
미진가쿠레 (33), 시키슈 (53), 슌진 (95), 심부름 아르토 (216).
