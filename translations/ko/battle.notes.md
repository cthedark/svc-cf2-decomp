# battle.json notes (Korean battle worker, 2026-11-24)

`battle.json` holds the kinds battle (312), rules_help (28) and support_hint (321): 661 keys,
every key of those kinds with Japanese text. Generated from
`work/l10n/ko/work/battle/battle_ko.py` (run it from the repo root; edit the .py, not the JSON).
Source: `work/l10n/ja.json`; terms from `work/l10n/ko/glossary.md`; the English pack was only
read for layout decisions.

- `check.py work/l10n/ko/battle.json`: 0 errors, 0 warnings.
- `merge_packs.py work/l10n/ko/work/battle/test-ko.json work/l10n/ko/core.json work/l10n/ko/battle.json`
  (scratch): 1602 strings, 0 merge warnings; check 0 errors, 2 warnings (core's text.896/898).
- `work/l10n/ko/work/battle/rows_real.py` lays every string out with real-size inserts (name
  4 tiles, card/ability 7 tiles, 4-digit number): no battle message is over 3 rows, no help
  page over its 14 rows (3105, 3117, 3120, 3121 and 3123 use exactly 14), hints take the same
  rows as the Japanese. A few one-row Japanese messages take two rows in Korean (1021,
  1049-1052, 1333/1334, 1530); I added `{br}` there myself so they wrap where it reads well.

## Checked on screen

Screenshots with core + battle merged (`work/l10n/ko/work/battle/shots.sh`, contact sheets in
`work/l10n/ko/work/battle/sheets/`):

- story_duel: battle menu (손패/조사/해설/공격/능력/종료), turn, draw, enter (`리 등장!`),
  discard, damage (`마르코 이외의{br}모든 캐릭터에게 대미지!`), `에너미체이서 사용합니까?` with 예/아니요,
  `대기 중입니다`, the hand list title `<name>의 손패`.
- tutorial (needs `--save work/game/cov/deck_save.sav`): the 2-row tutorial pages 1500-1622.
- glossary_options (same save): help pages 3100-3127, all inside the window (zoom:
  `sheets/zoom1.png`).
- bot_hints (save `work/bot/opp18_1.sav`): Zett's hints, for example
  `원호의 "?"는{br}"얼음 공격"으로 이어지는군.` and `"?"로 된 부분이 없군.`

The replays drift from the Japanese timing, so they show other cards and pages than the
Japanese runs. Not reached on screen: 1009/1175 (the `공격!`/`응전!` area after a name),
1182/1292 (discard-list title), the status screen 1183.

Replay note for later runs: the tutorial and glossary_options inputs start from CONTINUE and
need `deck_save.sav`. Without it they stop in name entry. That happens with any pack and
with no pack at all, so it is not caused by the translation.

## Decisions

- **Speech level.** です/ます sentences use 합니다체 (`~합니다`, `~해 주십시오`). Bare `~した!` results
  use the plain written past (`~했다!`, `~없었다!`), the way Korean game logs read. Short
  noun cries stay short: `{card:name} 등장!`, `{card:name} 파워업!`, `파워다운!`, `경직!`.
- **Particles after inserts** (none depend on 받침):
  - Players are `{name:player}님` and `{name:opponent}님`, as in core.
  - After `{card:name}`/`{card:ability}` I use only 의, 에게, 에서, 이외, 카드를/카드로, or a comma
    with the subject dropped (`{card:name}, 손패로 돌아갔다!`).
  - Two cards: `{card:name}, {card:name}{br}둘 다 ...` / `둘에게 ...`.
  - "Ability became X" (1098/1197): `...능력이 바뀌었다!{br}새 능력: {card:ability}`.
  - No `(을)를`-style forms were needed.
- **Terms.** 더미, 손패, 버림패, 필드, 응전, 원호, 경직, 합체공격, 관통 대미지 come from the glossary.
  ターゲット is 대상, as in core's battle menus. シャッフル is 셔플. 1番手/2番手 is 첫 번째/두 번째.
  お助けカード is 도우미 카드. 待ったなしの一本勝負 is 무르기 없는 한판 승부.
- **Plain-text menus** (1000-1005, 1044, 1048, 1079-1083, 1176, 1177, 1191, 1650) use core's
  labels for the matching `{menu}` strings (1200-1223), with `{col:N}` at the Japanese item
  columns. 예/아니요 sit at `{col:3}`/`{col:12}`.
- **1009 / 1175** (` の攻撃!` / ` が応戦!`, a 10-tile area drawn after a name) are
  `{col:1}공격!` / `{col:1}응전!`. A `의`/`가` after the area's gap would look detached, and
  "<name> 공격!" reads as a headline.
- **List titles 1180-1182 / 1290-1292** are `의 손패` / `의 더미` / `의 버림패`. 의 is safe after any
  name. 1290's area was measured at 4 tiles and `의 손패` takes 3.5. If 1292's area is also
  4 tiles, `의 버림패` (4.5 tiles) loses its last half tile. That screen was not reached.
- **1183** (status screen): `x` at column 6, where the Japanese has ×, the same as English.
- **1187-1190** name the cards from core: 큐비 (Q-Bee), 유리 (Juli), 유니 (Juni).
- **1503**: the main menu's picture title is still DECK WORK, so the text says `DECK WORK에서`.
  If the Korean picture pack renames that title, this line must change with it.
- **Tutorial / rules.** Fullwidth Ａ.-Ｄ. become ASCII `A.`-`D.`, and ・ bullets become `- `.
  Readings in titles (手札(てふだ) etc.) are dropped. Titles are centred with `{col:N}`.
  場 is "필드", so 3114 says `캐릭터가 공방을 펼치는 곳을 "필드"라고 합니다` to avoid
  "the field is called the field". すごろく is 주사위 놀이.
- **Support hints** (Zett, short 반말 per the glossary): `원호의 "?"는{br}"<theme>"(으)로 이어지는군.`
  Two themes: `"<a>"(으)로, 그리고{br}"<b>"(으)로 이어지는군.` (으)로 is computed from each theme
  word's 받침 (`ro()` in the script). The fixed lines are `"?"로 된 부분이 없군.` and
  `이 정도라면{br}직접 생각해 봐.` 3200 is `{speaker:22}{card:name}인가...`.
- **The hints name a theme, not the partner cards.** Your task text said hints "name which cards
  support the card". The Japanese does not do that. It gives a theme that links the card to
  the partners its Support list still shows as "?", so the hint stays a hint. I kept that, as
  the English pack did. I chose each Korean theme word after checking the real partners
  (card records, `work/cards.json`; listed with Korean names in
  `work/l10n/ko/work/battle/sup.txt`), so each word fits the actual cards. If you want the
  partner names added, `sup.txt` has them and `hint()` could append them, but that goes
  beyond the source and spoils the "?" mechanic.

## Unsure (to check with the user)

Theme words I could not pin down:

- せんしっぽ (켄수 69: 아테나, 진겐사이, 유운) -> `전사다움`. It may be 戦士っぽい (Psycho Soldier), but I
  could not confirm it.
- ホジホジ (장거한 71: 김갑환, 준훈, 빅토르) -> `후비적후비적`, the sound of picking at an ear or nose.
  I did not confirm that these characters do it.
- よゆう (유리 22: 료, 로버트, 댄) -> `여유`. This keeps the Japanese word's vagueness.
- 人きり (겐쥬로 46) -> `살인검객`. ロリキャラ (모모 300) -> `꼬마 소녀`. キリシタン (보먼 294) -> `크리스천`.
- とさベン (마코토 203) -> `토사 사투리`. Korean has no common name for Tosa dialect.
- オニ (잔쿠로 58) -> `오니`. ジジィ -> `영감`. バウンサー (이글 285) -> `바운서`.

## Proposed (glossary)

- ターゲット = 대상, シャッフル = 셔플, お助けカード = 도우미 카드, 待機中 = 대기 중,
  1番手/2番手 = 첫 번째/두 번째, 一番上/一番下 = 맨 위/맨 아래.
- Glyph shapes, as the English worker found: on screen `{g:0x1ED}` draws as ● and `{g:0x1EC}`
  as ■. The glossary's game-terms table only lists the codes. This changes no strings.
