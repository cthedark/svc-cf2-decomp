# battle.json notes (battle worker, 2026-11-24)

`battle.json` holds the kinds battle (312), rules_help (28) and support_hint (321): 661 keys,
every key of those kinds with Japanese text. Generated from
`work/l10n/en/work/battle/battle_en.py` (run it from the repo root; edit the .py, not the JSON).
`check.py work/l10n/en/battle.json`: 0 errors, 0 warnings. Merged with core.json
(`work/l10n/en/work/battle/test-en.json`, scratch): 0 merge warnings, check 0 errors (the 2
warnings are core's text.896/898).

Left untranslated: text.220-222 (system). 220 is only `{g:vs}` and 221 is `+` plus `{g:vs}`.
222's bytes (ROM 0x0F0E83: `40 6F 8D 65 02 80 40x6 24 40 00`) decode as `　たんか二　…{g:vs}　`. It sits
in a run of space/VS-glyph strings, "たんか二" is not a word that fits any screen, and it was
never seen drawn. It looks like layout data, not text, so I left it alone.

## Checked on screen

I took screenshots with core + battle merged, using `work/build-en/cf2-l10n-shot`
(`work/l10n/en/work/battle/shots.sh`; contact sheets in `work/l10n/en/work/battle/sheets/`):

- story_duel: battle menu, turn, draw, enter, discard and damage messages, the `Use X?` prompt.
- tutorial: the 2-row tutorial pages (text 1500-1622).
- glossary_options: the help pages (3107, 3113, 3115, 3116, 3121-3124).
- bot_hints: Zett's hints (3200 + card).

All of these drew within their windows. The replays drift from the Japanese timing, as
expected, so they show different cards and pages than the Japanese runs.

## Decisions

- Battle messages are short, mostly one or two rows, like the Japanese. 相手 = "the opponent",
  自分 = "your". Game terms are capitalised as in the glossary (Hand, Draw Pile, Discard Pile,
  Field, Turn, Support, Counter, Frozen/Unfrozen, Ability).
- Number messages put an even count of characters before `{num}` where it was easy
  ("took", "used", "gained", "built up", "No. {num}", "{num} left."), so no half-tile gap.
- The plain-text menu strings (1000-1005, 1044, 1048, 1079-1083, 1176, 1177, 1191, 1650) use
  core's labels for the matching `{menu}` strings (1200-1223), with `{col:N}` at the Japanese
  item columns. Yes/No on row 2 is `{col:3}Yes{col:12}No`.
- 1009/1175 (" の攻撃!" / " が応戦!", a 10-tile area drawn after a name) became
  `{col:1}attacks!` / `{col:1}counters!`.
- 1180-1182 / 1290-1292 (の手札 / の山札 / の捨て札 after a name) are `'s Hand`, `'s Pile` and
  `'s Discard`. 1290's area was measured at 4 tiles. If the 捨て札 area is also 4 tiles,
  `'s Discard` (5 tiles) is cut to `'s Disca`. It was not reached on screen.
- 1183 (status screen): `Draw Pile` / `Hand` / `Discard`, then `x` at column 6 where the
  Japanese has ×.
- 1503: the main menu's picture title is DECK WORK, so the text says `In DECK WORK`.
- Rules help: every page fits its 14 rows of 18 tiles. The longest is 3105, at exactly 14
  rows. Titles are centred with `{col:N}`. Bullets are `- `.
- Support hints, two templates:
  `The link for the "?" Support:{br}"<theme>".`
  `The links for the "?" Supports:{br}"<a>" and{br}"<b>".`
  "There's no "?" on this one." and "This one's easy enough. Work it out yourself." cover
  the fixed lines. The Japanese gives a THEME that links the card to the partners its
  Support list still shows as "?"; it never names the cards. I kept that, so the hint stays
  a hint. I picked the English theme words after checking the real support partners
  (card records +0x2A/+0x2C/+0x2E, `work/cards.json`), so each word fits the actual cards.
  For example, Robert's "Rich folks" covers Ryo, Ken and Karin.
  The task brief said hints "name which cards support the card". If the parent wants
  that, the partner lists are in `work/l10n/en/work/battle/sup.txt`, and the hint builder
  could append names. That would spoil the "?" mechanic and go beyond the source.

## Limits seen on screen (engine, not text)

- An insert ends on a tile boundary. A name with an odd number of letters therefore leaves a
  half tile after it: "RikuA 's Turn.", "Lee  enters!". Even-length names look right. Core's
  `{name:player}'s Hand` has the same gap.

## Unsure theme words (support hints)

- よゆう (Yuri, 22: Ryo, Robert, Dan) -> "Taunting". The word means composure. I guessed it
  points at Art of Fighting-style taunts.
- せんしっぽ (Kensou, 69: Athena, Chin, Yun) -> "Warrior-ish". I could not place this word;
  it may mean 戦士っぽい or refer to Psycho Soldier.
- ホジホジ (Chang, 71: Kim, Jhun Hoon, Victor) -> "Nose-picking". The word is the sound of
  picking at an ear or nose; I did not confirm that these characters do it.
- かざま (Akira, 244) -> "Kazama" (the family name of Akira and Kazuki).
- ちょうえつしたもの (Gill, 284) -> "Transcendent beings".
- ロリキャラ (Momo, 300) -> "Little girls".

## Proposed (glossary)

- Glyph shapes: the screenshots show `{g:0x1EE}` as ▲ (on play), `{g:0x1EC}` as ■ (used by
  the player, Freezes) and `{g:0x1ED}` as ● (always active). glossary.md pairs 0x1EE with ●,
  0x1EC with ▲ and 0x1ED with ■. Its meanings per code are right; only the shape names are
  swapped. This changes no strings, since every string uses the glyph codes.
- 2番手 / 1番手 (the order in a United Attack) -> "second / first character".
- 待機中 -> "Waiting...".
- お助けカード -> "helper cards". I used this instead of "support cards" so it does not
  clash with Support.
