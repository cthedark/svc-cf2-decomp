# Term decisions applied 2026-11-24 (user, native Korean speaker)

Backups of every part, the merged pack, the glossary and each edited generator input:
`work/l10n/ko/backup_terms/`. Edits are in the generator inputs (`work/strings_ko.py`,
`work/cards_ko.py`, `work/battle/battle_ko.py`, `work/cardtext/cardtext_ko.py`,
`work/story2/story2_ko.py`, `work/build_glossary.py`, `work/glossary_head.md`) by
`work/apply_terms.py` + `work/apply_terms2.py`, then rebuilt (`build_core.py --graphics`,
`battle_ko.py`, `cardtext/build.py`, `story2/build.py`, `build_glossary.py`) and merged.
Every builder reproduced its old JSON byte for byte before the edit.

Totals: 107 strings changed in `work/l10n/ko.json` (3313 strings, 0 errors, the same 2
pre-existing warnings text.896/898). 더미: 100 strings / 137 occurrences before, 0 after.

## 1. 山札 = 덱 (100 strings)

core 3 (text.351, 1208, 1209), battle 51 (battle messages, tutorial, rules help 3104/3120/3121),
cardtext 46. Particles follow the new final consonant (덱으로, 덱을, 덱이, 덱과, "덱"이라고).
山札の上から = 덱 맨 위부터 (was 더미 위에서): 2003, 2029, 2123, 2166, 2180, 2204, 2347, 2359,
2362, 2398. text.1302 각 플레이어 덱의 카드를 (no double 의).

Places where デッキ and 山札 meet, worded so they do not blur:

- text.351 (rules glossary list): デッキ = 덱, 山札 = **덱(뽑을카드)** (6 tiles, before column 7).
- text.3104 (rules page 山札): heading **덱(뽑을 카드)**; "배틀 스타트 시 셔플한 각자의 덱은
  배틀 중에 카드를 뽑는 곳이 됩니다. 이것도 "덱"이라고 합니다." then 덱 throughout.
- text.3100 (rules page デッキ) unchanged: it already defines 덱 as the 50 cards you build.
- text.1520-1522 (tutorial, deck shuffled at battle start): 1522 それ以外は山札です =
  "나머지는 덱에 남아{br}뽑을 카드가 됩니다." (was 나머지는 더미입니다).
- Deck-building texts (text.1500-1507, 41-48, deck menus) only use デッキ: no change.

## 2. Character names

Unchanged: Korean-release names and Korean names (김갑환, 장거한, 최번개 ...) as before.

## 3. Same-spelled card names

Checked by script over all 424 card names and the 32 speaker names (Korean equal, Japanese
different, also comparing names with their suffix removed): only two pairs, no speaker
collides with a card.

- card.111 がい (Gai, BURIKI-ONE) = **가이/BO**; card.181 ガイ (Guy) stays 가이.
- card.194 ユーリ (Juli, Street Fighter) = **유리/SF**; card.22 ユリ (Yuri Sakazaki) stays 유리.

Style: the pack's existing series tag `/XX` (류/BF, 카에데/OM), on the lesser-known card only,
so the famous one keeps its plain name. Not parentheses: `(T)`, `(S)`, `(H)` ... already mean
illustrator cards. Not a transliteration difference for ユーリ: Korean has no long-vowel mark,
so ユーリ and ユリ both come out 유리, and a Western-style 율리 would not follow the Japanese.
Room: 3.5 tiles each. Literal mentions updated: text.1189/1190 (battle, "유리/SF와 유니"),
text.2172 (card text, "유니"와 "유리/SF"). No story, profile or support-hint text spells these
names out; `{card:name}` inserts update by themselves.

## 4. Picture-pack words in text (6 strings)

Scanned with `work/terms_scan.py` (each Japanese button/title/place word of
`work/gfx/ko/make_ko_pack.py` SPEC -> texts naming it -> does the Korean use the pack word).

| Key | Before | After |
|---|---|---|
| text.1503 | 1.DECK WORK에서 | 1.덱 관리에서 |
| text.657 | 카드를 주려면 ... | 카드 주기에는 ... |
| text.3101 | 덱을 짜는 데 | 덱을 만드는 데 (tut.step1 덱 만들기) |
| text.3102 | 배틀 시작 시 | 배틀 스타트 시 (tut.step2) |
| text.3104 | 배틀 시작 시 | 배틀 스타트 시 (also item 1) |
| text.4293 | "카드파이터즈" | "카드 파이터즈" (title.logo) |

Already matching: 스토리, 세이브, 프리배틀, 엑시비션, 튜토리얼, 카드메뉴, 합체공격, 선공/후공,
승리/패배 (1178/1179), CF스쿨, 조이풀 공원, 듀얼룸, 아지트, 파워드 랩, MV랜드, 루스터 교회,
CP호, 뱅가드, 로스트 월드, 카드부, 이사장실, 카드앨범, 트레이드머신. No text names 통신
데스매치, 용어 해설, 카드 받기, or the tutorial steps 3-7. Left on purpose: dialogue verbs
(이겼다 / 졌다 for 勝ち / 負け, 카드를 줄게 for カードをあげる), 카드파이터 for a person
(正義のカードファイター), 조이조이 in text (see below). Table in glossary.md
"Picture-pack words".

## Picture changes I would recommend (not made; work/gfx/ko untouched)

- town.sign_shop hi-res art 로스트월드 -> 로스트 월드 if it fits, to match the place label
  and the text (the native sign reads LOST W anyway).
- town.place_joyjoy / bg.6 read 조이 조이 because the two words sit on repeated tiles; text
  keeps 조이조이. Fine as is; only if the label could be drawn as one word.
- None of the button words reads worse than the text's word, so no other change.
