# English translation brief (phase 6b, 2026-11-24)

Goal: a playable English language pack so the user (who cannot read Japanese) can test the
whole game. Quality target: a natural, faithful translation a player can follow, matching
the game's light, comic tone; not a literal gloss. Korean follows later from the same
glossary.

## Hard rules

- Source is ONLY the Japanese in `work/l10n/ja.json` (exported from the user's ROM). Never
  read, use or copy the fan English IPS patch (`english-patch-ips/`) or any published
  fan translation of this game. Do not look up existing translations online. Official
  English names of SNK and Capcom characters, moves and series (e.g. Terry Bogard, Ryu,
  Chun-Li, "Power Wave") are general knowledge and should be used.
- The translation is committed (user decision, 2026-11-24): `lang/en.json` is the source of
  truth; this folder holds the glossary and notes. The Japanese source (`work/l10n/ja.json`)
  and the picture packs (`work/gfx/en/pack`, built from the ROM by
  `tools/gfx/lang/make_en_pack.py`) stay in `work/` and are never committed. The parts were
  written under `work/l10n/en/` and merged with `tools/l10n/merge_packs.py`.
- Do not git commit, push or touch the git index. Do not edit files outside
  `work/l10n/en/` except where your task says so.
- Tags (`{br}`, `{name:player}`, `{card:name}`, `{num}`, `{yesno}`, `{choice2}`,
  `{speaker:N}`, `{menu:...}`, `{item:...}`, `{g:...}`, `{col:N}` ...) are described in
  `docs/l10n.md`. Structural tags must stay exactly as in the source and in the same
  order; you may move `{br}` line breaks (the engine also word-wraps), and `{col:N}` only
  in translations. Keep `{g:...}` icon glyphs (BP/SP icons, ■ ● ▲ ability marks).
- Fit: each entry's `layout` says how much room it has (`line` = tiles per line, `tiles`
  = total, `fixed` = hard limit). The font draws two Latin characters per 8x8 tile, so a
  line of 18 tiles holds about 36 characters, a 54-tile card text about 108. Dialogue
  windows show 3 lines per page; longer text pages automatically. Names and labels are one
  line and are cut if too long: keep them within their room. Abbreviate rather than
  overflow.
- Validate with `python3 tools/l10n/check.py work/l10n/en/<file>.json` (the file must be a
  language file: `{"format":"cf2-l10n/1","language":"en","name":"English","strings":{...}}`).
  Fix every error. Read the overflow warnings and shorten where they are real.

## Style

- Player-facing voice: friendly, short sentences, game terms capitalised as in the glossary
  (`work/l10n/en/glossary.md`, owned by the glossary worker; follow it exactly; if a term is
  missing, add a note under "Proposed" at the end of your own report, do not edit it).
- Keep each character's voice (rough, polite, childish, robot-like "...-robo" endings ->
  e.g. a "Beep!"/"-bot" tic, etc.); keep jokes and puns working in English where possible,
  and note real puns you could not keep.
- Japanese names: Hepburn romanisation for original characters unless the glossary says
  otherwise; SNK/Capcom characters use their official English names.
- No mojibake, no Japanese left, ASCII plus common punctuation (the font has Latin-1 too).

## Output

Write your strings as a language file `work/l10n/en/<your part>.json` and a short report
`work/l10n/en/<your part>.notes.md` (decisions, untranslatable puns, entries you were
unsure of). The parent merges the parts with `tools/l10n/merge_packs.py` (written by the
glossary worker).
