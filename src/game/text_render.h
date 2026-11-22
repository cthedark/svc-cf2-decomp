// SPDX-License-Identifier: MIT
// The tile text renderer: walks a string and draws one glyph per tile into a
// text area (see text.h for how text areas work).
#pragma once

#include "text.h"

namespace cf2::game::text {

// A text area being drawn. The ROM routines keep these in registers:
// XIX = dest, H = column, L = count, QH = capacity, QL = row_width, QWA = colours.
struct TextArea {
	uint32_t dest = 0;       // next tile pattern to write (0xA000 + 16 * tile)
	uint8_t column = 0;      // glyphs since the last line break (may run past row_width)
	uint8_t count = 0;       // tiles used so far
	uint8_t capacity = 0;    // tiles in the area
	uint8_t row_width = 0;   // tiles per row
	Colours colours{ 1, 3 };
};

inline uint32_t tile_address(uint16_t tile) { return kCharRam + 16u * (tile & 0x1FF); }

// Why drawing stopped (the ROM returns it in A).
enum TextStatus : uint8_t {
	TEXT_END = 0,             // the string ended
	TEXT_FULL_AT_BREAK = 1,   // the area filled up at a line break; the text goes on after it
	TEXT_YES_NO = 2,          // a yes/no prompt was drawn (code 0C/0D)
	TEXT_CHOICES = 3,         // a choice list or menu was drawn (code 09/0A/0E)
	TEXT_FULL = 0xFF,         // the area is full and the text goes on
};

struct TextResult {
	uint32_t next = 0;    // where the string continues
	TextStatus status = TEXT_END;
	// Tiles used when the text stopped; for choices and menus, the window's row
	// width. For a full area at a line break: the tiles used before that break.
	uint8_t width = 0;
	uint8_t code = 0;     // the control code that ended the text (09, 0A, 0C, 0D, 0E), else 0
};

// The window and menu variables in RAM 0x4120-0x417F that the renderer reads
// and, for prompts, choices and menus, sets up for the cursor code.
struct TextWindow {
	Ref<uint8_t> row0_width;     // 0x4120: widest text drawn in menu row 0
	Ref<uint8_t> row1_width;     // 0x4121: row 1
	Ref<uint8_t> row2_width;     // 0x4125: row 2
	Ref<uint8_t> alt_prompt;     // 0x412A: non-zero = use the second yes/no layout
	Ref<uint8_t> layout;         // 0x4158: 2 = menus use 2 rows of the window, else 4 (prompt one row lower)
	Ref<uint8_t> width;          // 0x415C: tiles per row of the window
	Ref<uint8_t> choice_count;   // 0x4168
	Ref<uint8_t> cursor;         // 0x416A: initial cursor item
	Ref<uint8_t> menu_c;         // 0x416C: menu header byte c (1 for built-in prompts), meaning unknown
	Ref<uint8_t> menu_flags;     // 0x416D: bit 7 = keep the cursor from the previous menu, bit 0 = a menu is up
	Ref<uint32_t> items;         // 0x4174: the menu's item records (x y up down left right label 0B)
	RefArray<uint8_t> item_offset;  // 0x4178: per item, its record's offset from `items`

	explicit TextWindow(Bus &b)
	    : row0_width(b, 0x4120), row1_width(b, 0x4121), row2_width(b, 0x4125), alt_prompt(b, 0x412A),
	      layout(b, 0x4158), width(b, 0x415C), choice_count(b, 0x4168), cursor(b, 0x416A), menu_c(b, 0x416C),
	      menu_flags(b, 0x416D), items(b, 0x4174), item_offset(b, 0x4178)
	{
	}
};

// RAM names inserted by codes 10/11 (8 bytes each, 0-terminated when shorter).
constexpr uint32_t kPlayerName = 0x42C0;
constexpr uint32_t kOpponentName = 0x42C8;

// 0x205FE2: draws the string at `src` into `area` (all control codes).
TextResult draw_text(Bus &bus, uint32_t src, TextArea &area);
// 0x206425: draws a string with no control codes but two-byte glyphs: every
// other byte below 0x20 is drawn as a glyph too.
TextResult draw_plain(Bus &bus, uint32_t src, TextArea &area);
// 0x206589: draws a name: like draw_plain, but code 10 inserts the player's
// name. Returns TEXT_END or TEXT_FULL; `src` is left after the last byte read.
TextStatus draw_name(Bus &bus, uint32_t &src, TextArea &area);

} // namespace cf2::game::text
