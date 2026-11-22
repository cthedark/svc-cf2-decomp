# Localisation notes (Phase 6 groundwork)

A dated evidence log for `tools/l10n/`, `src/game/l10n*`, `src/game/font*`, `lang/` and
`third_party/cf2mono8/`. Each claim gives the method and a confidence: **confirmed**
(checked by running it), **likely** (follows from reading code or data, not separately
tested), **guess**. Corrections go below the original claim; nothing is deleted. The
translator guide and file formats are in `docs/l10n.md`. Addresses are CPU addresses unless
marked as ROM offsets.

## 2026-11-22

### Where the game draws text (cf2-l10n-probe)

`cf2-l10n-probe` runs a script on the interpreter. At every entry of 0x205FE2
(draw_text), 0x206425 (plain), 0x206589 (name), 0x206651/0x206686 (card name / ability
name) and 0x2067FF (string lookup) it records the source, the area (capacity, row width),
the window variables 0x415C/0x4158 and the caller (the return address on the stack).
`tools/l10n/probe_all.sh` runs it over all nine `tests/inputs` scripts, and
`tools/l10n/probe_summary.py` summarises the output. Confidence: confirmed (runs of
2026-11-22, 731-941 distinct draws per long script).

- Dialogue box: callers 0x20589A, 0x2058D1 and 0x205906 inside 0x205875 draw **one row
  per call** with capacity = row width = 18 (0x415C), layout 2 or 3. String lookups for
  dialogue come from 0x205767 and 0x205816 (cont_20573D). Confirmed (probe).
- On screen the three text rows are at y = 116, 126 and 136, from x = 8. That is 8-px rows
  2 px apart, so the box's line spacing is not one tile row. Method: diff of the Japanese
  and English frame 440. Confirmed.
- Before drawing, the dialogue code reads the string itself: `cp (XDE),0x08` at 0x205767
  and the control-code skipper 0x205FB3. 0x205FB3 reads `08 xx` (speaker -> 0x4132) and
  also skips one parameter byte after a `17`; no string has a leading `17`. So ROM code does
  walk strings byte by byte, and a translation must be in the game's byte encoding. Method:
  disassembly 0x205600-0x205900 (`work/game/dasm.sh`). Confirmed for what is read; the `17`
  case is likely unused.
- Speaker name labels: string lookups by 0x206543 (ids 3000+). Card names: 0x206651 from
  0x21960D (hand list), 0x242628, 0x23B868, 0x23B8EE, 0x24E28A and 0x2522C6, room 7-8 tiles.
  Confirmed (probe).
- The name drawer 0x206589 loops back to its own entry for every character, so its
  "entries" include every position in a name. The exporter keeps only first entries.
  Confirmed (probe counts: 11,899 interior entries from 0x20667D).
- Fixed strings inside the program, drawn through draw_text with capacity 1-2: "/" at
  0x2196B2, "ＳＰ" at 0x219706 (bold glyphs 0x253 0x250), "×" at 0x23B6F9, "?" at
  0x24E6FA. The name entry grid is at 0x247A56 (68 tiles, rows of 17). 0x239E81 is
  frame-piece glyphs 1A 13 10 10 (UI tiles), not text. Code reference to a menu item label:
  0x232E5F loads 0x2E72F2 (the prompt item "よろしいですか?" inside a menu record). Method:
  probe + a scan of the code region for 24-bit immediates that point at string starts.
  Confirmed (probe/scan); 0x232E5F's use is likely.
- Strings built in RAM at 0x64D0 and 0x6510 are drawn by draw_text/draw_plain (counters,
  composed labels). They are not exported. Confirmed (probe); what builds them is not
  examined.

### Menu records: the "prompt" is an item

`docs/formats.md` says prompt strings sometimes follow a menu record without their own
pointer. They are in fact the record's last item: header `0E 03 00 00 0B` = 3 items, and
the third item is `00 00 00 00 00 00` + prompt label + `0B`, then the `00`. The
renderer draws `count` items, so it draws the prompt as an item at x=0, y=0.
`tools/extract/text.py` stops parsing at the first `00` byte where an item starts, which is
why it listed 73 of these labels as unreferenced. Method: hex of 0x0E7202, 0x0FBA62,
0x0E89DB and the renderer's menu loop (`text_render.cpp` menu()). Confirmed: every menu
string round-trips with count-driven parsing (below).

### Export (tools/l10n/export.py)

Every main-table string, card name/ability name, program string and debug label is
decoded into tagged text (`tools/l10n/cf2text.py`), formatted, parsed back and encoded,
and the export stops unless the bytes are identical. All **3,881 entries round-trip**.
Counts (2026-11-22, `work/l10n/summary.txt`):

| Kind | Entries | Glyphs |
|---|---|---|
| story | 1,349 | 31,193 |
| story_menu | 41 | 968 |
| card_profile | 425 | 16,835 |
| card_text | 425 | 9,695 |
| support_hint | 321 | 6,325 |
| battle | 312 | 5,066 |
| battle_menu | 24 | 374 |
| rules_help | 28 | 3,501 |
| system | 242 | 3,241 |
| system_menu | 5 | 74 |
| card_name | 424 | 1,890 |
| card_ability | 220 | 1,239 |
| speaker_name | 34 | 116 |
| debug | 24 | 192 |
| prompt_label | 2 | 23 |
| ui_label | 4 | 5 |
| name_entry | 1 | 68 |
| **total** | **3,881** | **80,805** |

Layout: 350 entries measured by the probe, 3,184 from their kind's most common measured
layout (marked as a guess), and 347 unknown (kinds the probe never saw drawn: rules help,
support hints, debug labels, prompt labels). Tags used in the source: `{br}` 4,213,
`{speaker}` 967, `{item}` 240, `{name:}` 165, `{card:}` 90, `{g:}` 78, `{menu}` 70,
`{num}` 29, `{yesno}` 25, `{choice2}` 4, `{text:}` 3, `{choice3}` 1. Confirmed.

### Loader design (src/game/l10n*)

- **Overlay.** Each translated string is encoded into the game's byte encoding and
  appended to an overlay. The frontend attaches the overlay as flash chip 1, which the
  machine maps at 0x800000-0x9FFFFF. It does this **after** `Machine::reset()`, so the HLE
  BIOS has already written 0x6C59 = 0 (no second chip) and the game's save code still sees
  one 16 Mbit chip. ROM code that walks a string reads the overlay like any cartridge
  byte. No edit to `src/ngpc/` was needed (`FlashChip::attach`, `Machine::flash(1)` were
  already public). Confirmed: the dialogue box (still the ROM routine in the generated
  code, and the game worker's readable version, both through `text::string_address`)
  shows overlay strings, pages them and reads their speaker byte (frames below).
- **Glyph numbers.** Translation tiles get glyph numbers 0x300-0x7FF, the two-byte codes
  `03 xx`-`07 xx` the renderer already decodes (0x100 * page + xx). The ROM font ends at
  0x2EF, so nothing clashes. The ROM's own text uses second bytes 00-1F after `01` (for
  example `01 0B` 385 times), so byte walkers must already treat the pair as one glyph.
  Second bytes 00-FF are therefore safe. Confirmed (count over all strings); that no other
  walker mishandles them is likely.
- **Hooks** (all no-ops when no language is active):
  1. `text::string_address` returns `l10n::remap(table entry)`.
  3. `text::draw_glyph` takes glyphs 0x300+ from the language's tiles.
  4. `draw_text`, `draw_plain`, `draw_name` and inserted strings remap a ROM string start
     to its translation. This covers card names drawn by card number, menu item labels
     the program points at directly, and program strings. The yes/no label goes through
     `glyph_of`, so a translated label may use two-byte glyphs; the ROM label has none, so
     it is drawn as before.
- **Remap table.** Keys are the ROM addresses of translated string starts and of every
  item label of a translated menu, when the translation has as many items as the ROM
  record.
- **Layout rule** (`l10n_tags.cpp` and `cf2text.layout()`): a full-width glyph takes a
  tile, and half-width glyphs pair up two per tile. A lone half-width glyph before a tag,
  a full-width glyph or the end takes its own tile. An empty cell is ROM glyph 0x40. The
  C++ and Python versions run the same 13 cases in `tools/l10n/testdata/layout_vectors.json`,
  and on the two samples they count the same cells (C++ 150 / Python 150 for English,
  114 / 114 for Korean). Confirmed.
- **Activation.** `cf2 --lang CODE|FILE` (and `cf2-l10n-shot --lang FILE`) loads the file,
  attaches the overlay, sets the language active and installs the readable routines
  ("all"). The old `--lang ja|en` of `cf2`, which set the BIOS language byte, is now
  `--bios-lang`. `--interpreter` with a language is refused (no overrides on the
  interpreter). Confirmed (runs).

### Screens covered

Checked by viewing `cf2-l10n-shot` frames of `tests/inputs/story_duel.txt` (with `--pin`),
2026-11-22. Confidence: confirmed for each screen listed.

| Screen | What shows translated | Frames (shots in work/l10n/shots/) |
|---|---|---|
| Story dialogue box | lines, pages, typewriter reveal, speaker label, player name insert (in the ROM font) | sheet1.png, sheet2.png, sheet3.png (frames 440-1100) |
| Yes/no prompt in the dialogue box | prompt text and the `{col:}`-placed label; the cursor works | sheet2.png, frame 830 (Korean column) |
| Duel hand list | card names (`card.N.name`) | sheet5.png, frame 5300 |
| Card picture label (hand, field, battle) | card names | sheet5.png, frames 5300, 6520 |

Every draw through the readable renderer is covered in the same way (battle messages,
menus, card texts, glossary, deck screens). Those screens use the same hooks but were not
viewed with a translation. Not covered:

- the name entry grid and the player's name, which stays as entered (ROM kana/capitals);
- opponent names at RAM 0x42C8 (copied there by ROM code, unchanged in the frames above);
- strings built in RAM (0x64D0, 0x6510);
- text that is graphics (title logo, "CARD BATTLE", "Set up", "first select", signs);
- the debug menu (keys accepted, not viewed).

### Font evaluation

Mock-ups from `tools/l10n/font_eval.py` on the Japanese frame 440 (made-up sample lines),
in `work/l10n/shots/eval/` (options.png, ko_compare.png). The in-game prototypes are the
sheets listed above. Viewed. Confirmed as images; the judgements are opinions.

| Option | Line in the box | Glyph numbers | Notes |
|---|---|---|---|
| (a1) ROM font, one per tile | 18 characters, capitals only | 0 | the patch-era look; "SAMPLE LINE ONE: A" fills a line; no lowercase in the ROM |
| (a2) CF2 Mono 8 half width, two per tile (**built**) | 36 characters | one per distinct letter pair (150 for the sample) | readable lowercase with descenders, same pixel grid as the game, every layout rule stays tile-exact |
| (a3) Galmuri7 proportional | ~30-34 characters | one per distinct tile of every line (thousands) | nicest Latin, but needs per-line tiles drawn at run time, so a different glyph scheme |
| (b1) CF2 Mono 8 Hangul, 7x7 in 8x8 (**built**) | 18 syllables | one per distinct syllable | legible at 4x scale; dense jamo (뷁, 쳇) get cramped; a space costs a whole tile |
| (b2) high-resolution text layer (Galmuri11 at 2x over a 4x picture, mock only) | 18 syllables, any font | none in the game | much clearer Hangul; the frontend must find text tiles on the planes (scroll, window, priority, palette) and draw over them; nothing at 1x; ties in with Phase 7 |

Recommendation:

- **English: (a2).** It is built, needs nothing from the frontend, and doubles the room per
  line compared with the ROM font.
- **Korean: (b1) now, with (b2) as a later option.** (b1) works in every frontend and at
  1x, and keeps the game's look. (b2) can reuse the same data later: the overlay already
  maps each translation tile to its characters, so a high-resolution layer can draw those
  characters over the tiles in the upscaling phase without changing the language files.
- **Fonts:** Galmuri v2.40.4, SIL OFL 1.1 (redistribution allowed, including modified
  versions; no Reserved Font Name is declared). The converted subset is committed as
  `third_party/cf2mono8/` under a new name with the original copyright and the licence.
  The other Galmuri files used for the mock-ups stay in `work/l10n/fonts/` and are not
  committed. Method: Galmuri's `ofl.md` and `LICENSE.txt`.
- Measured: GalmuriMono7 has 4-px advances for all 94 printable ASCII characters (3 px of
  ink) and 8-px advances for all 11,172 Hangul syllables (7x7 ink, baseline at the bottom).
  53 glyphs (accented capitals and similar) do not fit 8x8 and are left out. Method:
  `tools/l10n/font.py`. Confirmed.

### Verification

| Check | Result |
|---|---|
| ctest, `work/build-l10n` (no ROM) | 23/23 pass. The l10n tests are `l10n_json`, `l10n_tags`, `l10n_font`, `l10n_layout`, `l10n_loader`, `l10n_hooks` and `l10n_python` (9 Python tests: codec round trips, the shared layout cases, check.py on a made-up source, glyph-name and program-string tables kept in step) |
| ctest, `work/build-l10n-recomp` (CF2_ROM) | 23/23 pass |
| `cf2-gamecheck --game all --poison`, `reload.txt` (deck_save save) | **same game**: 3,259 ticks, 0 differing |
| `cf2-gamecheck --game text,card --poison`, `story_duel.txt` | **same game**: 47,353 ticks, 0 differing (1 single-tick tearing, not counted) |
| `cf2-gamecheck --game all --poison`, `story_duel.txt` | **different** from tick 3,671: RAM 0x4080-0x4082. The same difference appears with `--game dialogue,window,card`, which installs none of the text routines my hooks are in. It comes from the parallel game worker's new dialogue/window routines, not from the l10n hooks. Reported to the parent. |
| `cf2-fntest`, `story_duel.txt` | all entries match (every text and card routine; e.g. draw_text 458, draw_glyph 9,720) |
| `cf2-fntest --synthetic`, `reload.txt` | all entries match, including 2,184 synthetic draw_text cases with both yes/no layouts (the `glyph_of` edit in yes_no) |

All runs are with the tree as of 2026-11-22 ~11:30, which includes the other workers'
uncommitted changes. Confidence: confirmed.

### Open issues

1. **Glyph budget for Korean.** 1,280 tiles per language. A full Korean translation of
   about 80k characters may need more distinct syllables (a guess: 1,100-1,500). If so,
   (a) reclaim kanji pages 0x100-0x1DF and 0x260-0x2EF (about 360 more) once every string
   that uses them is translated, or (b) allocate glyph numbers per screen. `check.py`
   reports the count.
2. **Yes/no cursor positions** are ROM data (item records at 0x2061B2-0x2061E1, referenced
   by 0x4174), so the second answer has one tile. Translating them needs those records
   in the overlay too.
3. **Opponent names / RAM names**: 0x42C8 is filled by ROM code. Whether it copies from
   text 3000+ (and would then copy at most 8 bytes of overlay encoding, 4 two-byte glyphs)
   is not examined.
4. **Name entry** (code.247A56) needs a redesign for Latin/Hangul input.
5. **Timing**: text length changes the typewriter reveal time, so frame-keyed scripts
   drift with a translation (seen: English is a few frames behind Japanese around frame
   700). A translated play-through needs scripts keyed to game state.
6. Kinds the probe never saw drawn (rules help, support hints) have no measured room.
   Scripts that reach those screens would fill it in.
7. `cf2-gamecheck --game all` on story_duel currently differs because of the dialogue
   routines (see Verification). Re-run once the game worker's change is final.
