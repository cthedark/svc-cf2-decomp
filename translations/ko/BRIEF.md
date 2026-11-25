# Korean translation brief (phase 6b, 2026-11-24)

Goal: a playable Korean language pack (text and pictures) for the user, a native Korean
speaker, to test the game. Quality target: natural, fluent Korean that a player enjoys,
faithful to the Japanese, keeping the game's light comic tone and each character's voice.

## Hard rules

- Source is the Japanese in `work/l10n/ja.json` (from the user's ROM). Translate from the
  Japanese. The finished English pack (`work/l10n/en.json`, `work/l10n/en/glossary.md`) may be
  read for context and term consistency, but never translate from the English alone. Never
  read or use the fan English IPS patch or any published fan translation of this game, and do
  not look up existing translations online. Official Korean names of SNK/Capcom characters,
  moves and series that are general knowledge (e.g. 테리 보가드, 류, 춘리, 파워 웨이브,
  아랑전설, 스트리트 파이터) should be used; when there is no established Korean name, use a
  natural Korean transliteration of the Japanese (외래어 표기법 style, the way Korean fans write
  it), noted in the glossary.
- The translation is committed (user decision, 2026-11-24): `lang/ko.json` is the source of
  truth; this folder holds the glossary and notes. The Japanese source (`work/l10n/ja.json`)
  and the picture packs (`work/gfx/ko/pack`, built from the ROM by
  `tools/gfx/lang/make_ko_pack.py`) stay in `work/` and are never committed. The parts were
  written under `work/l10n/ko/` and merged with `tools/l10n/merge_packs.py`.
- Do not git commit, push or touch the git index.
- Tags (`{br}`, `{name:player}`, `{card:name}`, `{num}`, `{yesno}`, `{choice2}`, `{speaker:N}`,
  `{menu:...}`, `{item:...}`, `{g:...}`, `{col:N}` ...) are described in `docs/l10n.md`.
  Structural tags must stay exactly as in the source and in the same order; you may move
  `{br}` line breaks; keep `{g:...}` icon glyphs.

## Korean specifics

- **Particles after inserted names.** `{name:player}`, `{name:opponent}`, `{card:name}`,
  `{card:ability}` and `{text:...}` are filled in at run time, so the final consonant (받침)
  is unknown. Never write a single particle form after them. Either rephrase so no particle
  follows (`{card:name} 카드를 ...` -> `카드 {card:name}...`, put the name at the end, use
  `{name:player}님` where polite), or use the paired form `(이)가`, `을(를)`, `은(는)`,
  `와(과)`, `(으)로` only as a last resort. The player's default name is 리쿠 (Riku): it fits
  the 2-syllable name field.
- **Speech levels.** Keep each character's register as in Japanese: casual 반말 among friends
  and kids, polite 해요체 for polite characters, 합니다체 for system messages and rules, rough
  speech for tough characters, Kansai-dialect characters can use a light regional or playful
  flavour (do not overdo it), Robo Mantle's ロボ ending -> a robotic tic such as "~로보!" or
  "삐빅!" (pick one, record it in the glossary).
- **Room.** One Hangul syllable takes a whole 8x8 tile; Latin letters and digits take half a
  tile; a space costs a tile. A dialogue line of 18 tiles holds about 18 syllables. Korean is
  usually close to the Japanese length, so aim for the same count of characters as the
  Japanese and avoid unnecessary spaces in tight labels (names, menu items, card names: drop
  spaces that are optional, e.g. 카드메뉴). Each entry's `layout` gives its room; names and
  labels are cut if too long.
- Game terms consistent with the glossary; standard Korean card-game vocabulary where it
  exists (덱, 패, 묘지/버림패 - choose one, 필드, 공격, 반격 ...).
- Validate with `python3 tools/l10n/check.py work/l10n/ko/<file>.json` (a language file:
  `{"format":"cf2-l10n/1","language":"ko","name":"한국어","fonts":[...],"strings":{...}}`).
  Fix every error; shorten real overflows. Characters missing from the font are reported.

## Output

Each worker writes `work/l10n/ko/<part>.json` and `work/l10n/ko/<part>.notes.md` (decisions,
puns you could not keep, unsure entries, proposed glossary additions). The parent merges with
`tools/l10n/merge_packs.py` into `work/l10n/ko.json`.
