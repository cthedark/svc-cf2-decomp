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

#include <cstdint>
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
	COUNT
};

struct Field {
	Id id;
	const char *key;    // the name in a pack's "layout" object
	int rom;            // the ROM's value
	int min, max;       // what the readable code handles
	const char *what;
};
const std::vector<Field> &fields();
const Field *find(const std::string &key);

class Table {
public:
	Table();
	int get(Id id) const { return m_v[id]; }
	bool changed(Id id) const;  // differs from the ROM's value
	bool any_changed() const;
	// Sets one field; false (and nothing changed) when the key is unknown or the
	// value is out of range.
	bool set(const std::string &key, int value, std::string *err);
	// Reads a pack's "layout" object: {key: integer, ...}. Every member is
	// checked; on any error nothing is changed. Then the fields are checked
	// together (check()).
	bool load(const l10n::Json &obj, std::string *err);
	// Constraints between fields (areas that must not overlap or leave the
	// screen); false with a message naming them.
	bool check(std::string *err) const;
	void reset();

private:
	int m_v[COUNT];
};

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
