# core.json notes (glossary worker, 2026-11-24)

`core.json` holds card names, ability names, speaker names, story menus, system text and
menus, battle menus, the yes/no labels, the small UI labels, the deck label format and the
pack's name entry grid. Generated from `work/l10n/en/work/{cards_en.py,strings_en.py}` by
`work/l10n/en/work/build_core.py`; `glossary.md` by `build_glossary.py` (edit the .py files,
then rerun both from the repo root).

Counts: card_name 424, card_ability 220, speaker_name 32 (all non-empty), story_menu 41,
system 188 of 191 non-empty, system_menu 5, battle_menu 24, prompt_label 2, ui_label 4,
ram_format 1: 941 keys. `check.py`: 0 errors, 2 warnings (text.896/898: the hand menu's
`{card:name}` item has 7 tiles before the next item; the insert can be 8; same as Japanese).

Left untranslated on purpose:
- text.220, text.221: only `{g:vs}` and `+`, no Japanese.
- text.222 `　たんか二　　　　　　{g:vs}　`: unclear what たんか二 is (a screen label next to a VS
  glyph?); not seen in any screenshot. Open question.
- code.247A56: the game's own kana grid; replaced by the pack's `name_entry` (ABC / abc pages).
- debug.*: test menu labels.

Decisions worth knowing:
- Hero default name **Riku** (リクト): "Rikuto" is 6 letters and the player name holds 5 bytes,
  so the name entry would start empty.
- Inserted names are not quoted (an insert starts on a tile boundary, so `"{card:name}"` drew
  as `" Terry"`); prefixes before inserts were made an even number of characters.
- Western Capcom names (M. Bison/Vega/Balrog, Akuma, Charlie, Darkstalkers and Red Earth
  English names); see glossary.
- Same-name cards told apart: Zero / ZERO, Marco / Marco R., Chris / Chris Redfield, Terry /
  Terry Bogard, Athena / Athena Asamiya, Roll / Roll Caskett, Mega Man / Volnutt, Akira /
  Akira/Rider, Kaede / Kaede/Awaken, Akari variants (AKARI = Ponta in disguise), Mukuro / Kenji.
- story menus: voices per character as listed in the glossary.

Unsure (romanised, no official English name known to me): Chonshu (12), Tsugumi (17),
Taizan (56), Takato (112), Rob Python (113), Touma (140), Zero Goki (235), Al & Ibn (239),
El (288); abilities Rojin Ken (12), Shikishu (53), Errand Run (216, おつかいアルト).
