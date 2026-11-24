// SPDX-License-Identifier: MIT
// Screen layout a language pack can change: where text areas sit and how many
// tiles they get, for the screens whose fixed layout limits a translation.
//
// Each field has the value the ROM uses (a constant in its code or data) and a
// range the readable code that uses it can handle. A language pack lists only
// the fields it changes, in a "layout" object of its file (docs/l10n.md,
// "Layout"):
//
//   "layout": { "prompt.yes_no.yes_x": 4, "prompt.yes_no.no_x": 11 }
//
// With no table active, or a field the pack leaves out, the readable code uses
// the ROM's value, so the game is unchanged (registers and memory as the ROM's).
// Evidence for each field: docs/notes-game.md (2026-11-22, wave 5).
#pragma once

#include "l10n_json.h"
#include "menu.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace cf2::game::layout {

enum Id : uint8_t {
	// Dialogue box prompts (the built-in item records the cursor code reads).
	// x = the label's first column in the text row; the cursor sits at x - 1.
	YES_X,         // yes/no prompt, "yes"           (records 0x2061B2 / 0x2061BE)
	NO_X,          // yes/no prompt, "no"
	ALT_YES_X,     // second yes/no layout (0x412A), "yes" (records 0x2061CA / 0x2061D6)
	ALT_NO_X,      // second yes/no layout, "no"
	CHOICE_X,      // 2- and 3-choice lists (09/0A), every choice (records 0x206356-0x206379)
	// Deck building card list (page 0x251E76): 8 rows from map row `LIST_TOP`.
	LIST_TOP,      // first row's map row
	LIST_KIND_X,   // ability kind icon column (1 tile, plane 1)
	LIST_NAME_X,   // card name column (plane 2)
	LIST_NAME_TILES,  // card name tiles per row
	LIST_COUNT_X,  // "in deck/owned" column (5 tiles, plane 2)
	// Card album list (page 0x25253F): 8 rows from map row 3.
	ALBUM_NUMBER_X,   // card number column ("S001": 4 tiles, plane 2)
	ALBUM_KIND_X,     // ability kind icon column (1 tile, plane 1)
	ALBUM_NAME_X,     // card name column (plane 2)
	ALBUM_NAME_TILES, // card name tiles per row
	ALBUM_COUNT_X,    // copies owned column (2 tiles, plane 2)
	// Menus (0E records, menu.h): 1 = lay out every translated menu automatically.
	MENU_AUTO,
	COUNT
};
// Fields registered from other files (added by the cards worker, wave 6): their
// ids run from COUNT up to kMaxFields (layout_cards.h); fields() lists them after
// the ones above, and Table::check() also runs check_card_fields().
constexpr int kMaxFields = 128;

struct Field {
	Id id;
	const char *key;    // the name in a pack's "layout" object
	int rom;            // the ROM's value
	int min, max;       // what the readable code handles
	const char *what;
};
const std::vector<Field> &fields();
const Field *find(const std::string &key);

class Table;
// The card screens' fields and their checks (layout_cards.cpp).
const std::vector<Field> &card_fields();
bool check_card_fields(const Table &t, std::string *err);

class Table {
public:
	Table();
	int get(Id id) const { return m_v[id]; }
	bool changed(Id id) const;  // differs from the ROM's value
	bool any_changed() const;
	// Sets one field; false (and nothing changed) when the key is unknown or the
	// value is out of range.
	bool set(const std::string &key, int value, std::string *err);
	// Reads a pack's "layout" object: {key: integer, ..., "menu.<text id>":
	// override, ...}. Every member is checked; on any error nothing is
	// changed. Then the fields are checked together (check()).
	bool load(const l10n::Json &obj, std::string *err);
	// Constraints between fields (areas that must not overlap or leave the
	// screen); false with a message naming them.
	bool check(std::string *err) const;
	void reset();

	// The override of the menu in text id `id` ("menu.<id>"), or nullptr.
	const menu::Override *menu(int id) const;
	const std::map<int, menu::Override> &menus() const { return m_menus; }
	// Reads one "menu.<id>" member: "auto", or {"auto": bool, "links": "auto" |
	// "record", "items": [{"x", "y", "width", "up", "down", "left", "right"}, ...]}
	// (every member optional). False with a message on anything else.
	static bool read_menu(const std::string &key, const l10n::Json &v, int &id, menu::Override &out,
	                      std::string *err);

private:
	int m_v[kMaxFields];
	std::map<int, menu::Override> m_menus;
};

// A constraint between fields, as data so that tools/l10n/check.py checks the
// same ones (schema_json(), tools/l10n/layout_schema.json).
struct Constraint {
	enum Kind : uint8_t {
		Less,      // spans[0].x < spans[1].x
		Within,    // every span ends at or before `max`
		Disjoint,  // no two spans overlap
	};
	struct Span {
		const char *x;  // field: first column
		const char *w;  // field: width in tiles, or nullptr: `tiles`
		int tiles;
	};
	Kind kind;
	std::vector<Span> spans;
	int max;
	const char *message;
	bool holds(const Table &t) const;
};
const std::vector<Constraint> &constraints();

// The schema of a pack's "layout" object as JSON: every field (key, ROM value,
// range, description), the constraints, and the "menu.<id>" override's members
// and ranges. tools/l10n/layout_schema.json is this text (cf2-menu-tests checks
// it and writes it with --write-schema); check.py reads that file.
std::string schema_json();

// Strings the game draws as a list of columns whose cursor positions are fixed
// in its code (the glossary pages: text 351 + page, drawn by 0x247DF0 into 91
// tiles in rows of 13; the list cursor 0x250343 stands one column left of each
// entry; the CARD MENU and deck build choices, text 41 and 44, in the dialogue
// box). Each row (one {br} line) of a translation loses its indent (leading
// blanks) and is split into cells at its first {col:} or, without one, at its
// first run of U+3000 (the Japanese lines its columns up with ideographic
// spaces); a row indented to the second column's cursor cell has only a second
// entry. Cell k starts at column col[k] and is cut to the room before the next
// column's cursor cell (or the row's end). The loader rewrites the translation
// that way (l10n.cpp); ROM text is not touched.
// (wave 8) The columns are layout fields (`col_key`, ROM values in `col`): the
// cursor's descriptor follows them (cursor.h), and the loader splits with
// on_table(), so text and cursor move together.
struct ColumnList {
	int first_id, last_id;
	int row_tiles;
	int col[2];
	const char *col_key[2];
};
const std::vector<ColumnList> &column_lists();
const ColumnList *column_list(int text_id);
// `cl` with its columns from table `t`.
ColumnList on_table(const ColumnList &cl, const Table &t);

// Ranges of a "menu.<id>" override (also in tools/l10n/layout_schema.json).
constexpr int kMenuIdMax = 6249;     // main text table ids (docs/l10n.md, Keys)
constexpr int kMenuLinkMax = 255;    // links are item indices (checked against the menu when applied)

// Reads the "layout" object of a language file at `path` (or a file that is
// just such an object), for tools and tests; a language pack's loader calls
// Table::load with the object it already parsed.
bool load_file(const std::string &path, Table &t, std::string *err);

// The table the readable code uses; nullptr = the ROM's layout.
const Table *active();
void set_active(const Table *table);

// The value of field `id` under the active table (the ROM's when none is active).
int get(Id id);

} // namespace cf2::game::layout
