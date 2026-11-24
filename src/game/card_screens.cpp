// SPDX-License-Identifier: MIT
// The duel hand list (ROM 0x2195C9-0x219631) and the card viewer's two pages
// (0x24DE7D-0x24DFBF, 0x24DFEB-0x24E066). Evidence: docs/notes-game.md (wave 6, cards).
#include "card_screens.h"

#include "cards.h"
#include "display.h"
#include "l10n.h"
#include "layout_cards.h"
#include "routines.h"
#include "screens.h"
#include "text_render.h"

namespace cf2::game::card_screens {

namespace {

enum : uint32_t {
	DRAW_CARD_NAME = 0x206651,
	DRAW_CARD_ABILITY = 0x206686,
	DRAW_TEXT_ID = 0x205FDD,
	DRAW_PLAIN = 0x206425,
	CARD_RECORD = 0x2518B1,
	RUN_COMMANDS = 0x200919,  // display command list runner
};

// The hand list: a u8 tile base per row (0x60, 0x68, ...) and its map record.
constexpr uint32_t kHandRowTiles = 0x21962D, kHandRecord = 0x21961F;
constexpr uint16_t kHandTiles = 0x60;
constexpr uint8_t kHandRows = 5;

// The viewer page's records and tiles.
constexpr uint32_t kViewKindRecord = 0x24E67C, kViewAbilityRecord = 0x24E68A, kViewLabelRecord = 0x24E698;
constexpr uint32_t kViewTextRecord = 0x24E6B4;  // its first 8 bytes; text and colours are filled in
constexpr uint32_t kViewTimer = 0x27F010, kViewTimerCopy = 0x647A;
constexpr uint16_t kKindTile = 0xAC, kLabelTiles = 0xA0, kAbilityTiles = 0xA1, kTextTiles = 0x60;
constexpr uint8_t kRomTextTiles = 54;
constexpr uint16_t kFirstAction = 0x141, kFirstReaction = 0x181;
constexpr uint16_t kTextAction = 0x46, kTextReaction = 0x47, kTextNoAbility = 0x48;
constexpr uint16_t kTextProfileHeading = 0x49, kTextProfileHeadingAcRe = 0x4A;
constexpr uint32_t kViewHeadingRecord = 0x24E6A6;
constexpr uint32_t kColours = 0x01030000;  // QWA = paper 1, ink 3
constexpr int kHandTileCost = 70, kViewTileCost = 81;  // fit to cf2-fntest per entry

void put_text(Bus &bus, Regs &r);
uint8_t label_width(uint8_t ability_tiles);

void wa(Regs &r, uint16_t v) { set_lo16(r.xwa, v); }
void bc(Regs &r, uint16_t v) { set_lo16(r.xbc, v); }
void hl(Regs &r, uint16_t v) { set_lo16(r.xhl, v); }
void h(Regs &r, uint8_t v) { set_byte1(r.xhl, v); }

// 0x200919 on one of the viewer's records without text. With the ROM's layout
// it runs on the ROM's record; otherwise the same panel goes on the map at the
// layout's cell with the layout's tiles (XIY is left past the ROM record).
void put_record(Bus &bus, Regs &r, uint32_t record, bool changed, uint8_t x, uint8_t y, uint8_t cols, uint8_t tiles)
{
	if (!changed) {
		r.xiy = record;
		call_routine(RUN_COMMANDS, r, bus);
		return;
	}
	const uint8_t flags = bus.read8(record + 1);
	const uint16_t entry = bus.read16(record + 6);
	screens::put_panel(bus, r, flags, x, y, cols, tiles, entry, record);
}

// (wave 8) hand.name.rows = 2: each name may go on into the map row under it
// (an entry is two rows high: its icons). Row k's second row is tiles 0x100 +
// tiles * k (0x100-0x127 are unused on the duel screen while the list shows:
// tools/game/tiles_used.py over story_duel's 12 hand list frames), on scroll
// plane 1 at (hand.name.x, hand.top + 2k + 1). The name is laid out in 2 rows
// of `tiles` (word wrap, the language's rules) in 16 scratch tiles 0x130-0x13F
// and copied.
constexpr uint16_t kHandSecondRowTiles = 0x100, kHandScratchTiles = 0x130;

void copy_tile(Bus &bus, uint16_t from, uint16_t to)
{
	for (uint32_t i = 0; i < 16; ++i)
		bus.write8(text::tile_address(to) + i, bus.read8(text::tile_address(from) + i));
	bus.charge(kHandTileCost);
}

void second_row_on_map(Bus &bus, int row, uint8_t tiles)
{
	const int x = layout::get(layout::HAND_NAME_X), y = layout::get(layout::HAND_TOP) + 2 * row + 1;
	for (int i = 0; i < tiles; ++i)
		bus.write16(display::record_address(uint8_t(x + i), uint8_t(y)), uint16_t(kHandSecondRowTiles + tiles * row + i));
}

void blank_second_rows(Bus &bus, uint8_t tiles)
{
	Regs t;
	set_lo16(t.xbc, kHandSecondRowTiles);
	set_byte1(t.xhl, uint8_t(tiles * kHandRows));
	screens::fill_glyph(bus, t, 0x20, kHandTileCost);
	for (int row = 0; row < kHandRows; ++row)
		second_row_on_map(bus, row, tiles);
}

void hand_name_two_rows(Bus &bus, uint16_t card, int row, uint8_t tiles)
{
	Regs t;
	set_lo16(t.xbc, kHandScratchTiles);
	set_byte1(t.xhl, uint8_t(2 * tiles));
	screens::fill_glyph(bus, t, 0x20, kHandTileCost);
	text::TextArea a;
	a.dest = text::tile_address(kHandScratchTiles);
	a.capacity = uint8_t(2 * tiles);
	a.row_width = tiles;
	a.colours = { 0, 3 };
	// a translated name is word-wrapped by the text path; a ROM name (two-byte
	// glyphs, no control codes) flows on into the second row
	const uint32_t name = cards::record_address(bus, card) + cards::NAME;
	if (l10n::remap(name) != name)
		text::draw_text(bus, name, a);
	else
		text::draw_plain(bus, name, a);
	for (int i = 0; i < tiles; ++i) {
		copy_tile(bus, uint16_t(kHandScratchTiles + i), uint16_t(kHandTiles + tiles * row + i));
		copy_tile(bus, uint16_t(kHandScratchTiles + tiles + i), uint16_t(kHandSecondRowTiles + tiles * row + i));
	}
	second_row_on_map(bus, row, tiles);
}

} // namespace

void hand_list(Bus &bus, Regs &r)
{
	bus.charge(120);
	const uint32_t saved_de = r.xde, saved_ix = r.xix;
	const uint8_t tiles = uint8_t(layout::get(layout::HAND_NAME_TILES));
	const bool rom_layout = tiles == 8 && layout::get(layout::HAND_NAME_X) == 3 && layout::get(layout::HAND_TOP) == 3 &&
	                        layout::get(layout::HAND_NAME_ROWS) == 1;
	wa(r, 0);
	const uint8_t first = uint8_t(bus.read8(r.xix) - bus.read8(r.xix + 2));  // first index shown
	set_byte0(r.xwa, uint8_t(first + first));
	r.xiy = bus.read16(r.xix + 4);
	set_lo16(r.xiy, uint16_t(lo16(r.xiy) + lo16(r.xwa)));  // the first card shown
	// blank the name tiles (transparent glyph 0x20)
	wa(r, 0x20);
	bc(r, kHandTiles);
	h(r, uint8_t(tiles * kHandRows));
	screens::fill_glyph(bus, r, 0x20, kHandTileCost);
	set_byte1(r.xde, first);
	set_byte0(r.xde, kHandRows);
	r.xwa = kHandRowTiles;
	const bool two_rows = layout::get(layout::HAND_NAME_ROWS) == 2;
	if (two_rows)
		blank_second_rows(bus, tiles);
	// a name for each shown index below the list's count, at most 5
	while (byte1(r.xde) < bus.read8(r.xix + 1)) {
		bus.charge(60);
		bc(r, 0);
		const uint8_t row = uint8_t(r.xwa - kHandRowTiles);
		set_byte0(r.xbc, rom_layout ? bus.read8(r.xwa) : uint8_t(kHandTiles + tiles * row));
		r.xwa += 1;
		const uint32_t row_ptr = r.xwa;
		wa(r, uint16_t(bus.read16(r.xiy) & 0x01FF));
		r.xiy += 2;
		if (two_rows) {
			hand_name_two_rows(bus, lo16(r.xwa), row, tiles);
			r.xwa = row_ptr;
			set_byte1(r.xde, uint8_t(byte1(r.xde) + 1));
			set_byte0(r.xde, uint8_t(byte0(r.xde) - 1));
			if (byte0(r.xde) == 0)
				break;
			continue;
		}
		set_hi16(r.xwa, 3);  // paper 0, ink 3
		h(r, tiles);
		call_routine(DRAW_CARD_NAME, r, bus);
		r.xwa = row_ptr;
		set_byte1(r.xde, uint8_t(byte1(r.xde) + 1));
		set_byte0(r.xde, uint8_t(byte0(r.xde) - 1));
		if (byte0(r.xde) == 0)
			break;
	}
	if (rom_layout) {
		r.xiy = kHandRecord;
		call_routine(RUN_COMMANDS, r, bus);
	} else {
		screens::put_panel(bus, r, 0, uint8_t(layout::get(layout::HAND_NAME_X)), uint8_t(layout::get(layout::HAND_TOP)),
		                   tiles, uint8_t(tiles * kHandRows), kHandTiles, kHandRecord);
	}
	r.xix = saved_ix;
	r.xde = saved_de;
}

void view_ability(Bus &bus, Regs &r)
{
	bus.charge(150);
	const uint16_t card = bus.read16(r.xiz + 0x42);
	const uint8_t ability_x = uint8_t(layout::get(layout::VIEW_ABILITY_X));
	const uint8_t ability_y = uint8_t(layout::get(layout::VIEW_ABILITY_Y));
	const uint8_t ability_tiles = uint8_t(layout::get(layout::VIEW_ABILITY_TILES));
	const bool ability_changed = ability_x != 2 || ability_y != 13 || ability_tiles != 8;
	const uint8_t label_tiles = label_width(ability_tiles);
	const uint8_t blank_tiles = label_tiles;  // the ROM blanks 10 tiles from 0xA0 (label and name)

	if (card >= kFirstAction) {
		// AC/RE card: no kind icon; the ACTION / REACTION label
		wa(r, 0x20);
		bc(r, kKindTile);
		h(r, 1);
		screens::fill_glyph(bus, r, 0x20, kViewTileCost);
		bc(r, kLabelTiles);
		h(r, blank_tiles);
		screens::fill_glyph(bus, r, 0x40, kViewTileCost);
		wa(r, card >= kFirstReaction ? kTextReaction : kTextAction);
		set_hi16(r.xwa, 0x0103);
		bc(r, kLabelTiles);
		hl(r, uint16_t(label_tiles << 8 | label_tiles));
		call_routine(DRAW_TEXT_ID, r, bus);
		put_record(bus, r, kViewLabelRecord, ability_changed, uint8_t(ability_x - 1), ability_y, label_tiles,
		           label_tiles);
	} else {
		// character card: kind icon, then the ability name or "no ability"
		r.xwa = bus.read32(kViewTimer);
		wa(r, bus.read16(r.xwa));
		bus.write16(kViewTimerCopy, lo16(r.xwa));
		wa(r, 0x20);
		bc(r, kKindTile);
		h(r, 1);
		screens::fill_glyph(bus, r, 0x20, kViewTileCost);
		wa(r, card);
		call_routine(CARD_RECORD, r, bus);
		set_byte0(r.xwa, uint8_t(bus.read8(r.xhl + 0x23) & 3));
		r.xhl = screens::kKindGlyphs;
		set_byte0(r.xwa, bus.read8(r.xhl + byte0(r.xwa)));
		bus.write8(screens::kScratch, byte0(r.xwa));
		bus.write8(screens::kScratch + 1, 0);
		r.xhl = screens::kScratch + 1;
		r.xde = screens::kScratch;
		set_hi16(r.xwa, 0x0103);
		bc(r, kKindTile);
		h(r, 1);
		call_routine(DRAW_PLAIN, r, bus);
		const uint8_t kind_x = uint8_t(layout::get(layout::VIEW_KIND_X));
		put_record(bus, r, kViewKindRecord, kind_x != 1 || ability_y != 13, kind_x, ability_y, 1, 1);
		bc(r, kLabelTiles);
		h(r, blank_tiles);
		screens::fill_glyph(bus, r, 0x40, kViewTileCost);
		wa(r, card);
		call_routine(CARD_RECORD, r, bus);
		set_byte0(r.xwa, uint8_t(bus.read8(r.xhl + 0x23) & 3));
		if (byte0(r.xwa) == 0) {
			r.xwa = kColours | kTextNoAbility;
			bc(r, kAbilityTiles);
			hl(r, uint16_t(ability_tiles << 8 | ability_tiles));
			call_routine(DRAW_TEXT_ID, r, bus);
		} else {
			wa(r, card);
			bc(r, kAbilityTiles);
			set_hi16(r.xwa, 0x0103);
			h(r, ability_tiles);
			call_routine(DRAW_CARD_ABILITY, r, bus);
		}
		put_record(bus, r, kViewAbilityRecord, ability_changed, ability_x, ability_y, ability_tiles, ability_tiles);
	}

	// the ability text (none for some cards: text id 0)
	bc(r, kTextTiles);
	h(r, kRomTextTiles);
	screens::fill_glyph(bus, r, 0x40, kViewTileCost);
	wa(r, card);
	call_routine(CARD_RECORD, r, bus);
	wa(r, bus.read16(r.xhl + 0x24));
	if (lo16(r.xwa) != 0)
		put_text(bus, r);
}

void view_profile(Bus &bus, Regs &r)
{
	bus.charge(120);
	const uint16_t card = bus.read16(r.xiz + 0x42);
	const uint8_t ability_x = uint8_t(layout::get(layout::VIEW_ABILITY_X));
	const uint8_t ability_y = uint8_t(layout::get(layout::VIEW_ABILITY_Y));
	const uint8_t ability_tiles = uint8_t(layout::get(layout::VIEW_ABILITY_TILES));
	const bool changed = ability_x != 2 || ability_y != 13 || ability_tiles != 8;
	const uint8_t label_tiles = label_width(ability_tiles);
	// no kind icon; the heading (text 0x49 for a character card, 0x4A for AC/RE)
	wa(r, 0x20);
	bc(r, kKindTile);
	h(r, 1);
	screens::fill_glyph(bus, r, 0x20, kViewTileCost);
	bc(r, kLabelTiles);
	h(r, label_tiles);
	screens::fill_glyph(bus, r, 0x40, kViewTileCost);
	wa(r, card <= 0x140 ? kTextProfileHeading : kTextProfileHeadingAcRe);
	set_hi16(r.xwa, 0x0103);
	bc(r, kLabelTiles);
	hl(r, uint16_t(label_tiles << 8 | label_tiles));
	call_routine(DRAW_TEXT_ID, r, bus);
	put_record(bus, r, kViewHeadingRecord, changed, uint8_t(ability_x - 1), ability_y, label_tiles, label_tiles);
	// the profile text: text id at +0x26 of the card record the viewer keeps at +0x70
	bc(r, kTextTiles);
	h(r, kRomTextTiles);
	screens::fill_glyph(bus, r, 0x40, kViewTileCost);
	r.xhl = bus.read32(r.xiz + 0x70);
	wa(r, bus.read16(r.xhl + 0x26));
	if (lo16(r.xwa) != 0)
		put_text(bus, r);
}

namespace {

// 0x24DF91-0x24DFBB / 0x24E038-0x24E062: WA = text id; puts the text into
// the text area through a record at the scratch buffer (the ROM's first 8
// bytes of 0x24E6B4, the area from the layout, text 0x80000000 | id, colours).
void put_text(Bus &bus, Regs &r)
{
	const uint8_t cols = uint8_t(layout::get(layout::VIEW_TEXT_COLS));
	const uint8_t rows = uint8_t(layout::get(layout::VIEW_TEXT_ROWS));
	const uint8_t x = uint8_t(layout::get(layout::VIEW_TEXT_X)), y = uint8_t(layout::get(layout::VIEW_TEXT_Y));
	// the record: the ROM's first 8 bytes (cell, cols, tiles from the layout),
	// then the text (0x80000000 | text id) and the colours, at the scratch buffer
	r.xix = screens::kScratch;
	r.xiy = kViewTextRecord;
	for (int i = 0; i < 2; ++i) {
		r.xbc = bus.read32(r.xiy);
		r.xiy += 4;
		bus.write32(r.xix, r.xbc);
		r.xix += 4;
	}
	if (x != 1 || y != 15 || cols != 18 || rows != 3) {
		bus.write16(screens::kScratch + 2, display::record_address(x, y));
		bus.write8(screens::kScratch + 4, cols);
		bus.write8(screens::kScratch + 5, uint8_t(cols * rows));
	}
	set_hi16(r.xwa, 0);
	r.xwa |= 0x80000000u;
	bus.write32(r.xix, r.xwa);
	r.xix += 4;
	bus.write16(r.xix, 0x0103);
	r.xix += 2;
	r.xiy = screens::kScratch;
	call_routine(RUN_COMMANDS, r, bus);
}

// The AC/RE label and the profile heading go into tiles 0xA0..: the ability
// name's tiles and 2 more (the ROM's 10), at most 12 (0xAC is the kind icon).
uint8_t label_width(uint8_t ability_tiles) { return ability_tiles + 2 > 12 ? 12 : uint8_t(ability_tiles + 2); }

} // namespace

} // namespace cf2::game::card_screens
