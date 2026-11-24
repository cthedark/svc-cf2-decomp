// SPDX-License-Identifier: MIT
// Card list cells (ROM 0x2522AD-0x252367, 0x2533B3-0x2533DC) and the number
// formatter they use (0x2182B1). Evidence: docs/notes-game.md (2026-11-22).
#include "screens.h"

#include "display.h"
#include "layout.h"
#include "layout_cards.h"
#include "routines.h"

#include <initializer_list>

namespace cf2::game::screens {

namespace {

// ROM routines of the list screen the page loop calls (no readable versions;
// what each does is a guess from a first look at the disassembly).
enum : uint32_t {
	LIST_SETUP_1 = 0x253445,
	LIST_SETUP_2 = 0x25347A,
	LIST_SETUP_3 = 0x252233,
	LIST_SETUP_4 = 0x253323,
	LIST_SETUP_5 = 0x2533FD,
	CLEAR_ITEMS = 0x253399,  // clears the row cards (+0x10 of the record at +0x32)
	SKIP_PAGES = 0x252286,   // WA = index in display order of the page's first owned card
	FIX_CURSOR = 0x2533DD,   // keeps the cursor row inside the rows drawn
	ROWS_RESET = 0x2533CA, ROWS_ADD = 0x2533D4, ROW_ITEM = 0x2533B3,
	COUNT_CELL = 0x2522C9, KIND_CELL = 0x252326,
	DRAW_CARD_NAME = 0x206651,
	// the album page
	ALBUM_SETUP = 0x252626,
	ALBUM_FIRST = 0x252647,        // DE = page (XIZ+0x47) * 8
	ALBUM_SEEN = 0x252650,         // WA = 0x550E + card (A), bit 7 = seen; XIY = its address
	ALBUM_COUNT_CELL = 0x252672,   // copies owned (2 tiles at 0x1A0 + 2 * row)
	ALBUM_NUMBER_CELL = 0x2526A1,  // tab letter + number (4 tiles at 0x140 + 4 * row)
};
constexpr uint16_t kAlbumNumberTiles = 0x140;
constexpr uint8_t kAlbumNumberWidth = 4;
constexpr uint32_t kTextColours = 0x01030000;  // QWA = paper 1, ink 3
constexpr uint32_t NUMBER_TEXT = 0x2182B1, IN_DECK_COUNT = 0x252315, DRAW_TEXT = 0x205FE2;

constexpr uint32_t kDisplayOrder = 0x66EC;  // u8 per index: card offset within the tab
constexpr uint32_t kTabSizes = 0x253462;    // u16 per tab: cards in the tab
// a tile copied, a card index looked at: fit to cf2-fntest --cost-report per page
// (they also absorb the cells' estimate errors)
constexpr int kTileCopyCost = 118, kAlbumTileCost = 84, kIndexCost = 40;
// The ROM's command records the page puts its cells on the map with
// (0x251F28 names, 0x251F36 counts, 0x251F1A kinds); 14 bytes each.
constexpr uint32_t kKindRecord = 0x251F1A, kRecordSize = 14;

void wa(Regs &r, uint16_t v) { set_lo16(r.xwa, v); }
void bc(Regs &r, uint16_t v) { set_lo16(r.xbc, v); }
void h(Regs &r, uint8_t v) { set_byte1(r.xhl, v); }

// 0x2067D5 (WA = glyph) / 0x2067D8 (glyph 0x40): H copies of a glyph into the
// tiles from BC. Leaves H = 0, every other register as it was.
void fill_tiles(Bus &bus, Regs &r, uint16_t glyph, int tile_cost = kTileCopyCost)
{
	const uint32_t desc = bus.read32(0x28D000);
	const uint32_t src = bus.read32(desc + 2) + uint16_t(glyph << 4);
	uint32_t dest = uint16_t(0xA000 + uint16_t(lo16(r.xbc) << 4));
	unsigned n = byte1(r.xhl) ? byte1(r.xhl) : 256;
	do {
		for (uint32_t i = 0; i < 16; ++i)
			bus.write8(dest + i, bus.read8(src + i));
		dest += 16;
		bus.charge(tile_cost);
	} while (--n);
	h(r, 0);
}

// 0x2522AD with `tiles` name tiles per row: the card's name (card = DE + the
// tab's first card) into tiles 0x160 + tiles * row (row = C). BC and DE kept.
void name_cell(Bus &bus, Regs &r, uint8_t tiles)
{
	const uint16_t row_bc = lo16(r.xbc), de = lo16(r.xde);
	wa(r, uint16_t(de + ListScreen(bus, r.xiz).first_card));
	bc(r, uint16_t(byte0(r.xbc) * tiles + kNameTiles));
	set_hi16(r.xwa, 0x0103);  // paper 1, ink 3
	h(r, tiles);
	call_routine(DRAW_CARD_NAME, r, bus);
	set_lo16(r.xde, de);
	bc(r, row_bc);
}

// 0x200919 with one opcode-8 record (no text): XIY moves past the record (only
// past its first 8 bytes when the queue was full); every other register but F
// is saved by 0x200919.
void put_cells(Bus &bus, Regs &r, uint8_t flags, uint8_t x, uint8_t y, uint8_t cols, uint8_t tiles, uint16_t entry,
               uint32_t record)
{
	const bool queued = display::panel(bus, flags, display::record_address(x, y), cols, tiles, entry);
	r.xiy = record + (queued ? kRecordSize : 8);
}

// Where a page's count cells go: the ROM's tiles, or the moved ones when the
// names take more than the ROM's 8 tiles per row.
uint16_t count_tiles(uint8_t name_tiles, uint16_t moved) { return name_tiles > 8 ? moved : kCountTiles; }

} // namespace

void fill_glyph(Bus &bus, Regs &r, uint16_t glyph, int tile_cost) { fill_tiles(bus, r, glyph, tile_cost); }

void put_panel(Bus &bus, Regs &r, uint8_t flags, uint8_t x, uint8_t y, uint8_t cols, uint8_t tiles, uint16_t entry,
               uint32_t record)
{
	put_cells(bus, r, flags, x, y, cols, tiles, entry, record);
}

void count_cell(Bus &bus, Regs &r, uint16_t tiles)
{
	const uint32_t row_bc = r.xbc, de = r.xde;
	call_routine(IN_DECK_COUNT, r, bus);  // WA = copies in the deck
	bc(r, 0xFF02);                        // width 2, big digits
	r.xhl = kScratch;
	call_routine(NUMBER_TEXT, r, bus);
	bus.write8(r.xhl, 0x2F);  // '/'
	r.xhl += 1;
	r.xix = uint16_t(kOwned + ListScreen(bus, r.xiz).first_card);
	wa(r, uint8_t(bus.read8(r.xix + int16_t(lo16(r.xde))) & 0x7F));
	bc(r, 0xFF02);
	call_routine(NUMBER_TEXT, r, bus);
	bc(r, uint16_t(byte0(row_bc) * kCountWidth + tiles));
	r.xde = kScratch;
	r.xwa = kTextColours | lo16(r.xwa);
	set_lo16(r.xhl, kCountWidth << 8 | kCountWidth);  // 5 tiles, rows of 5
	call_routine(DRAW_TEXT, r, bus);
	set_lo16(r.xde, lo16(de));  // 16-bit pops
	bc(r, lo16(row_bc));
}

void album_count_cell(Bus &bus, Regs &r, uint16_t tiles)
{
	const uint32_t row_bc = r.xbc, de = r.xde;
	// 0x252661: A = copies owned of the row's card, XIY = its byte
	wa(r, 0);
	r.xiy = kSeen;
	set_lo16(r.xiy, uint16_t(lo16(r.xiy) + lo16(r.xde) + ListScreen(bus, r.xiz).first_card));
	wa(r, uint8_t(bus.read8(r.xiy) & 0x7F));
	bus.charge(40);
	bc(r, 0xFF02);  // width 2, big digits
	r.xhl = kScratch;
	call_routine(NUMBER_TEXT, r, bus);
	bc(r, uint16_t(byte0(row_bc) * kAlbumCountWidth + tiles));
	r.xde = kScratch;
	r.xwa = kTextColours | lo16(r.xwa);
	set_lo16(r.xhl, kAlbumCountWidth << 8 | kAlbumCountWidth);
	call_routine(DRAW_TEXT, r, bus);
	set_lo16(r.xde, lo16(de));
	bc(r, lo16(row_bc));
}

void count_step(Bus &bus, Regs &r)
{
	enum : uint32_t {
		PAD_B = 0x2008FB, PAD_A = 0x200900, PAD_LEFT_RIGHT = 0x2008C5,  // Z clear / carry set: pressed
		DECK_ROOM = 0x25250F,     // A = 0: the deck can take the change C
		CURSOR_CARD = 0x249053,   // WA = the card under the cursor
		SOUND = 0x207A09, DECK_TOTAL = 0x252368, BLINK_RECORD = 0x249CE3,
	};
	ListScreen s(bus, r.xiz);
	Ref<uint8_t> blink_timer(bus, r.xiz + 0x0E), blink_off(bus, r.xiz + 0x0F);
	bus.charge(60);
	// B: back to the list (the row is drawn again), A: set the count to the one
	// kept at +0x51, LEFT/RIGHT: one copy more or less
	enum { NONE, SET, REDRAW } act = NONE;
	call_routine(PAD_B, r, bus);
	if (!(r.f & FLAG_Z)) {
		blink_timer = 0;
		blink_off = 0;
		act = REDRAW;
	} else {
		call_routine(PAD_A, r, bus);
		if (!(r.f & FLAG_Z)) {
			call_routine(CURSOR_CARD, r, bus);
			set_lo16(r.xde, lo16(r.xwa));
			set_byte0(r.xhl, bus.read8(r.xiz + 0x51));
			blink_timer = 0;
			blink_off = 0;
			act = SET;
		} else {
			call_routine(PAD_LEFT_RIGHT, r, bus);  // C = +1 / -1
			if (r.carry()) {
				call_routine(DECK_ROOM, r, bus);
				if (byte0(r.xwa) == 0) {
					call_routine(CURSOR_CARD, r, bus);
					set_lo16(r.xde, lo16(r.xwa));
					r.xix = kInDeck;
					uint8_t l = uint8_t(bus.read8(r.xix + int16_t(lo16(r.xde))) + byte0(r.xbc));
					set_byte0(r.xhl, l);
					if (l == 0xFF || l > 3)
						return;
					r.xix = kOwned;
					set_byte1(r.xhl, uint8_t(bus.read8(r.xix + int16_t(lo16(r.xde))) & 0x7F));
					if (l > byte1(r.xhl))
						return;
					wa(r, 0x4005);
					call_routine(SOUND, r, bus);
					act = SET;
				}
			}
		}
	}
	if (act == SET) {
		r.xix = kInDeck;
		bus.write8(r.xix + int16_t(lo16(r.xde)), byte0(r.xhl));
		call_routine(DECK_TOTAL, r, bus);
		r.xiy = BLINK_RECORD;
		call_routine(0x200919, r, bus);
		blink_timer = 0;
		blink_off = 0;
		act = REDRAW;
	}
	// the cursor's row blinks: drawn for 17 ticks, blank for 17
	if (act == REDRAW || blink_timer == 0) {
		const uint8_t name_tiles = uint8_t(layout::get(layout::LIST_NAME_TILES));
		call_routine(CURSOR_CARD, r, bus);
		set_lo16(r.xde, uint16_t(lo16(r.xwa) - s.first_card));
		bc(r, bus.read8(r.xiz + 0x38));
		const uint16_t row_bc = lo16(r.xbc), de = lo16(r.xde);
		if (blink_off == 0) {
			count_cell(bus, r, count_tiles(name_tiles, kListCountTilesMoved));
			name_cell(bus, r, name_tiles);
			call_routine(KIND_CELL, r, bus);
		} else {
			bc(r, uint16_t(byte0(row_bc) * kCountWidth + count_tiles(name_tiles, kListCountTilesMoved)));
			h(r, kCountWidth);
			fill_tiles(bus, r, 0x40);
			set_lo16(r.xde, de);
			bc(r, uint16_t(byte0(row_bc) * name_tiles + kNameTiles));
			h(r, name_tiles);
			fill_tiles(bus, r, 0x40);
			set_lo16(r.xde, de);
			bc(r, uint16_t(byte0(row_bc) + kKindTiles));
			wa(r, 0x20);
			h(r, 1);
			fill_tiles(bus, r, 0x20);
			set_lo16(r.xde, de);
			bc(r, row_bc);
		}
	}
	blink_timer = uint8_t(blink_timer + 1);
	if (blink_timer <= 0x10)
		return;
	blink_timer = 0;
	blink_off = uint8_t(blink_off ^ 1);
}

void list_page(Bus &bus, Regs &r)
{
	bus.charge(300);
	for (uint32_t a : { LIST_SETUP_1, LIST_SETUP_2, LIST_SETUP_3, LIST_SETUP_4, LIST_SETUP_5 })
		call_routine(a, r, bus);
	const uint8_t name_tiles = uint8_t(layout::get(layout::LIST_NAME_TILES));
	const uint16_t counts = count_tiles(name_tiles, kListCountTilesMoved);
	// blank the cells: names, counts (opaque blank), kind icons (transparent)
	bc(r, kNameTiles);
	h(r, uint8_t(name_tiles * kRows));
	fill_tiles(bus, r, 0x40);
	bc(r, counts);
	h(r, kCountWidth * kRows);
	fill_tiles(bus, r, 0x40);
	wa(r, 0x20);
	bc(r, kKindTiles);
	h(r, kRows);
	fill_tiles(bus, r, 0x20);
	call_routine(ROWS_RESET, r, bus);
	call_routine(CLEAR_ITEMS, r, bus);
	r.xix = kOwned;
	set_byte0(r.xbc, kRows);
	call_routine(SKIP_PAGES, r, bus);  // WA = the first index of the page

	// one row for each owned card, in display order, until 8 rows or the tab ends
	ListScreen s(bus, r.xiz);
	bc(r, 0);
	for (;;) {
		bus.charge(kIndexCost);
		r.xix = kDisplayOrder;
		set_lo16(r.xde, bus.read8(r.xix + int16_t(lo16(r.xwa))));  // DE = the card's offset in the tab
		set_lo16(r.xix, uint16_t(kOwned + s.first_card + lo16(r.xde)));
		if (bus.read8(r.xix) != 0) {
			bus.charge(120);
			const uint16_t index = lo16(r.xwa);
			name_cell(bus, r, name_tiles);
			count_cell(bus, r, counts);
			for (uint32_t a : { KIND_CELL, ROW_ITEM, ROWS_ADD })
				call_routine(a, r, bus);
			wa(r, index);
			bc(r, uint16_t(lo16(r.xbc) + 1));
			if (lo16(r.xbc) >= kRows)
				break;
		}
		wa(r, uint16_t(lo16(r.xwa) + 1));
		r.xix = kTabSizes;
		set_lo16(r.xhl, uint16_t(s.tab * 2));
		if (lo16(r.xwa) >= bus.read16(r.xix + int16_t(lo16(r.xhl))))
			break;
	}

	// the cells on the map: names and counts on plane 2, the kind icons on plane 1
	const uint8_t top = uint8_t(layout::get(layout::LIST_TOP));
	put_cells(bus, r, display::PLANE2, uint8_t(layout::get(layout::LIST_NAME_X)), top, name_tiles,
	          uint8_t(name_tiles * kRows), 0x0200 | kNameTiles, kKindRecord + kRecordSize);
	put_cells(bus, r, display::PLANE2, uint8_t(layout::get(layout::LIST_COUNT_X)), top, kCountWidth,
	          kCountWidth * kRows, uint16_t(0x0200 | counts), kKindRecord + 2 * kRecordSize);
	put_cells(bus, r, 0, uint8_t(layout::get(layout::LIST_KIND_X)), top, 1, kRows, 0x2000 | kKindTiles, kKindRecord);
	call_routine(FIX_CURSOR, r, bus);
}

void album_page(Bus &bus, Regs &r)
{
	bus.charge(300);
	for (uint32_t a : { LIST_SETUP_1, LIST_SETUP_2, ALBUM_SETUP, LIST_SETUP_5 })
		call_routine(a, r, bus);
	const uint8_t name_tiles = uint8_t(layout::get(layout::ALBUM_NAME_TILES));
	const uint16_t counts = count_tiles(name_tiles, kAlbumCountTilesMoved);
	// blank the cells: names, numbers, counts (opaque blank), kind icons (transparent)
	bc(r, kNameTiles);
	h(r, uint8_t(name_tiles * kRows));
	fill_tiles(bus, r, 0x40, kAlbumTileCost);
	bc(r, kAlbumNumberTiles);
	h(r, kAlbumNumberWidth * kRows);
	fill_tiles(bus, r, 0x40, kAlbumTileCost);
	bc(r, counts);
	h(r, kAlbumCountWidth * kRows);
	fill_tiles(bus, r, 0x40, kAlbumTileCost);
	wa(r, 0x20);
	bc(r, kKindTiles);
	h(r, kRows);
	fill_tiles(bus, r, 0x20, kAlbumTileCost);
	call_routine(ROWS_RESET, r, bus);
	call_routine(ALBUM_FIRST, r, bus);  // DE = page * 8

	// one row per card index of the tab, 8 per page: number always, the rest
	// only for a card the player has seen
	ListScreen s(bus, r.xiz);
	bc(r, 0);
	for (;;) {
		bus.charge(kIndexCost);
		const uint16_t index = lo16(r.xde);
		r.xix = kDisplayOrder;
		set_lo16(r.xde, bus.read8(r.xix + int16_t(index)));  // DE = the card's offset in the tab
		call_routine(ALBUM_SEEN, r, bus);                     // A = 0x550E + card, bit 7: seen
		if (byte0(r.xwa) & 0x80) {
			name_cell(bus, r, name_tiles);
			album_count_cell(bus, r, counts);
			call_routine(KIND_CELL, r, bus);
		}
		call_routine(ALBUM_NUMBER_CELL, r, bus);
		call_routine(ROWS_ADD, r, bus);
		set_lo16(r.xde, index);
		bc(r, uint16_t(lo16(r.xbc) + 1));
		if (lo16(r.xbc) >= kRows)
			break;
		set_lo16(r.xde, uint16_t(index + 1));
		r.xix = kTabSizes;
		set_lo16(r.xhl, uint16_t(s.tab * 2));
		if (lo16(r.xde) >= bus.read16(r.xix + int16_t(lo16(r.xhl))))
			break;
	}

	// the cells on the map (ROM records 0x2525FC names, 0x2525E0 numbers,
	// 0x25260A counts, 0x2525EE kinds)
	const uint8_t top = uint8_t(layout::get(layout::LIST_TOP));
	put_cells(bus, r, display::PLANE2, uint8_t(layout::get(layout::ALBUM_NAME_X)), top, name_tiles,
	          uint8_t(name_tiles * kRows), 0x0200 | kNameTiles, 0x2525FC);
	put_cells(bus, r, display::PLANE2, uint8_t(layout::get(layout::ALBUM_NUMBER_X)), top, kAlbumNumberWidth,
	          kAlbumNumberWidth * kRows, 0x0200 | kAlbumNumberTiles, 0x2525E0);
	put_cells(bus, r, display::PLANE2, uint8_t(layout::get(layout::ALBUM_COUNT_X)), top, kAlbumCountWidth,
	          kAlbumCountWidth * kRows, uint16_t(0x0200 | counts), 0x25260A);
	put_cells(bus, r, 0, uint8_t(layout::get(layout::ALBUM_KIND_X)), top, 1, kRows, 0x2000 | kKindTiles, 0x2525EE);
	call_routine(FIX_CURSOR, r, bus);
}

namespace {

// The card shop / trade machine list (0x252C64-0x252D65, wave 7).
enum : uint32_t {
	SHOP_SETUP = 0x2529B1,        // E = rows per page: +0x48 = pages - 1, the page kept in range
	SHOP_COUNT_CELL = 0x2529E7,   // "chosen/owned": 0x510E + card / 0x64F6 + card, 5 tiles at 0x1A0 + 5 * row
	SHOP_COPIES_CELL = 0x252C2B,  // copies owned (0x64F6 + card), 2 tiles at 0x1A0 + 2 * row
	CURSOR_CARD = 0x249053,       // WA = the card under the cursor
};
// The page's map records (14 bytes each): names, counts, the trade machine's
// copies count, kinds.
constexpr uint32_t kShopNameRecord = 0x252D2E, kShopCountRecord = 0x252D3C, kShopCopiesRecord = 0x252D4A,
                   kShopKindRecord = 0x252D58;
constexpr uint8_t kShopRows = 5;

// +0x41 = 7 or 8: a trade machine list, which shows copies owned instead of "chosen/owned".
bool shows_copies(Bus &bus, const Regs &r)
{
	const uint8_t mode = bus.read8(r.xiz + 0x41);
	return mode == 7 || mode == 8;
}

} // namespace

void shop_page(Bus &bus, Regs &r)
{
	bus.charge(300);
	call_routine(LIST_SETUP_1, r, bus);
	call_routine(LIST_SETUP_2, r, bus);
	set_byte0(r.xde, kShopRows);
	for (uint32_t a : { uint32_t(SHOP_SETUP), uint32_t(LIST_SETUP_4), uint32_t(LIST_SETUP_5) })
		call_routine(a, r, bus);
	const uint8_t name_tiles = uint8_t(layout::get(layout::SHOP_NAME_TILES));
	// blank the cells: names, counts (opaque blank), kind icons (transparent)
	bc(r, kNameTiles);
	h(r, uint8_t(name_tiles * kShopRows));
	fill_tiles(bus, r, 0x40);
	bc(r, kCountTiles);
	h(r, kCountWidth * kShopRows);
	fill_tiles(bus, r, 0x40);
	wa(r, 0x20);
	bc(r, kKindTiles);
	h(r, kShopRows);
	fill_tiles(bus, r, 0x20);
	call_routine(ROWS_RESET, r, bus);
	call_routine(CLEAR_ITEMS, r, bus);
	r.xix = kOwned;
	set_byte0(r.xbc, kShopRows);
	call_routine(SKIP_PAGES, r, bus);  // WA = the first index of the page

	// one row for each owned card, in display order, until 5 rows or the tab ends
	ListScreen s(bus, r.xiz);
	bc(r, 0);
	for (;;) {
		bus.charge(kIndexCost);
		r.xix = kDisplayOrder;
		set_lo16(r.xde, bus.read8(r.xix + int16_t(lo16(r.xwa))));  // DE = the card's offset in the tab
		set_lo16(r.xix, uint16_t(kOwned + s.first_card + lo16(r.xde)));
		if (bus.read8(r.xix) != 0) {
			bus.charge(140);
			const uint16_t index = lo16(r.xwa);
			name_cell(bus, r, name_tiles);
			r.xix = shows_copies(bus, r) ? SHOP_COPIES_CELL : SHOP_COUNT_CELL;
			call_routine(r.xix, r, bus);
			for (uint32_t a : { KIND_CELL, ROW_ITEM, ROWS_ADD })
				call_routine(a, r, bus);
			wa(r, index);
			bc(r, uint16_t(lo16(r.xbc) + 1));
			if (lo16(r.xbc) >= kShopRows)
				break;
		}
		wa(r, uint16_t(lo16(r.xwa) + 1));
		r.xix = kTabSizes;
		set_lo16(r.xhl, uint16_t(s.tab * 2));
		if (lo16(r.xwa) >= bus.read16(r.xix + int16_t(lo16(r.xhl))))
			break;
	}

	// the cells on the map, from row 3: names and the count on plane 2, kinds on plane 1
	constexpr uint8_t top = 3;
	put_cells(bus, r, display::PLANE2, uint8_t(layout::get(layout::SHOP_NAME_X)), top, name_tiles,
	          uint8_t(name_tiles * kShopRows), 0x0200 | kNameTiles, kShopNameRecord);
	if (shows_copies(bus, r))
		put_cells(bus, r, display::PLANE2, uint8_t(layout::get(layout::SHOP_COPIES_X)), top, kAlbumCountWidth,
		          kAlbumCountWidth * kShopRows, 0x0200 | kCountTiles, kShopCopiesRecord);
	else
		put_cells(bus, r, display::PLANE2, uint8_t(layout::get(layout::SHOP_COUNT_X)), top, kCountWidth,
		          kCountWidth * kShopRows, 0x0200 | kCountTiles, kShopCountRecord);
	put_cells(bus, r, 0, uint8_t(layout::get(layout::SHOP_KIND_X)), top, 1, kShopRows, 0x2000 | kKindTiles,
	          kShopKindRecord);
	call_routine(FIX_CURSOR, r, bus);
}

void shop_blink(Bus &bus, Regs &r, bool redraw)
{
	Ref<uint8_t> blink_timer(bus, r.xiz + 0x0E), blink_off(bus, r.xiz + 0x0F);
	bus.charge(20);
	if (redraw || blink_timer == 0) {
		const uint8_t name_tiles = uint8_t(layout::get(layout::SHOP_NAME_TILES));
		call_routine(CURSOR_CARD, r, bus);
		set_lo16(r.xde, uint16_t(lo16(r.xwa) - ListScreen(bus, r.xiz).first_card));
		bc(r, bus.read8(r.xiz + 0x38));
		const uint16_t row_bc = lo16(r.xbc), de = lo16(r.xde);
		if (blink_off == 0) {
			// (the ROM draws "chosen/owned" here in every mode, also over the
			// trade machine's copies cells)
			call_routine(SHOP_COUNT_CELL, r, bus);
			name_cell(bus, r, name_tiles);
			call_routine(KIND_CELL, r, bus);
		} else {
			bc(r, uint16_t(byte0(row_bc) * kCountWidth + kCountTiles));
			h(r, kCountWidth);
			fill_tiles(bus, r, 0x40);
			set_lo16(r.xde, de);
			bc(r, uint16_t(byte0(row_bc) * name_tiles + kNameTiles));
			h(r, name_tiles);
			fill_tiles(bus, r, 0x40);
			set_lo16(r.xde, de);
			bc(r, uint16_t(byte0(row_bc) + kKindTiles));
			wa(r, 0x20);
			h(r, 1);
			fill_tiles(bus, r, 0x20);
			set_lo16(r.xde, de);
			bc(r, row_bc);
		}
	}
	blink_timer = uint8_t(blink_timer + 1);
	if (blink_timer <= 0x10)
		return;
	blink_timer = 0;
	blink_off = uint8_t(blink_off ^ 1);
}

// --- the card gift list (CARD TRADE GIFT -> CARD CHOICE; wave 8) -------------------

void chosen_count_cell(Bus &bus, Regs &r, uint16_t tiles)
{
	const uint32_t row_bc = r.xbc, de = r.xde;
	const uint16_t first = ListScreen(bus, r.xiz).first_card;
	r.xix = uint16_t(kInDeck + first);
	wa(r, bus.read8(r.xix + int16_t(lo16(r.xde))));  // copies chosen
	bc(r, 0xFF02);                                    // width 2, big digits
	r.xhl = kScratch;
	call_routine(NUMBER_TEXT, r, bus);
	bus.write8(r.xhl, 0x2F);  // '/'
	r.xhl += 1;
	r.xix = uint16_t(kOwned + first);
	wa(r, bus.read8(r.xix + int16_t(lo16(r.xde))));  // copies owned (the whole byte)
	bc(r, 0xFF02);
	call_routine(NUMBER_TEXT, r, bus);
	bc(r, uint16_t(byte0(row_bc) * kCountWidth + tiles));
	r.xde = kScratch;
	r.xwa = kTextColours | lo16(r.xwa);
	set_lo16(r.xhl, kCountWidth << 8 | kCountWidth);  // 5 tiles, rows of 5
	call_routine(DRAW_TEXT, r, bus);
	bus.charge(100);  // cf2-fntest (card_gift): ROM 1,922 states per entry
	set_lo16(r.xde, lo16(de));  // 16-bit pops
	bc(r, lo16(row_bc));
}

void gift_page(Bus &bus, Regs &r)
{
	bus.charge(300);
	call_routine(LIST_SETUP_1, r, bus);
	call_routine(LIST_SETUP_2, r, bus);
	set_byte0(r.xde, kRows);
	for (uint32_t a : { uint32_t(SHOP_SETUP), uint32_t(LIST_SETUP_4), uint32_t(LIST_SETUP_5) })
		call_routine(a, r, bus);
	const uint8_t name_tiles = uint8_t(layout::get(layout::LIST_NAME_TILES));
	const uint16_t counts = count_tiles(name_tiles, kListCountTilesMoved);
	// blank the cells: names, counts (opaque blank), kind icons (transparent)
	bc(r, kNameTiles);
	h(r, uint8_t(name_tiles * kRows));
	fill_tiles(bus, r, 0x40);
	bc(r, counts);
	h(r, kCountWidth * kRows);
	fill_tiles(bus, r, 0x40);
	wa(r, 0x20);
	bc(r, kKindTiles);
	h(r, kRows);
	fill_tiles(bus, r, 0x20);
	call_routine(ROWS_RESET, r, bus);
	call_routine(CLEAR_ITEMS, r, bus);
	r.xix = kOwned;
	set_byte0(r.xbc, kRows);
	call_routine(SKIP_PAGES, r, bus);  // WA = the first index of the page

	// one row for each owned card, in display order, until 8 rows or the tab ends
	ListScreen s(bus, r.xiz);
	bc(r, 0);
	for (;;) {
		bus.charge(kIndexCost);
		r.xix = kDisplayOrder;
		set_lo16(r.xde, bus.read8(r.xix + int16_t(lo16(r.xwa))));  // DE = the card's offset in the tab
		set_lo16(r.xix, uint16_t(kOwned + s.first_card + lo16(r.xde)));
		if (bus.read8(r.xix) != 0) {
			bus.charge(120);
			const uint16_t index = lo16(r.xwa);
			name_cell(bus, r, name_tiles);
			chosen_count_cell(bus, r, counts);
			for (uint32_t a : { KIND_CELL, ROW_ITEM, ROWS_ADD })
				call_routine(a, r, bus);
			wa(r, index);
			bc(r, uint16_t(lo16(r.xbc) + 1));
			if (lo16(r.xbc) >= kRows)
				break;
		}
		wa(r, uint16_t(lo16(r.xwa) + 1));
		r.xix = kTabSizes;
		set_lo16(r.xhl, uint16_t(s.tab * 2));
		if (lo16(r.xwa) >= bus.read16(r.xix + int16_t(lo16(r.xhl))))
			break;
	}

	// the cells on the map, with the deck list's records (and so its layout)
	const uint8_t top = uint8_t(layout::get(layout::LIST_TOP));
	put_cells(bus, r, display::PLANE2, uint8_t(layout::get(layout::LIST_NAME_X)), top, name_tiles,
	          uint8_t(name_tiles * kRows), 0x0200 | kNameTiles, kKindRecord + kRecordSize);
	put_cells(bus, r, display::PLANE2, uint8_t(layout::get(layout::LIST_COUNT_X)), top, kCountWidth,
	          kCountWidth * kRows, uint16_t(0x0200 | counts), kKindRecord + 2 * kRecordSize);
	put_cells(bus, r, 0, uint8_t(layout::get(layout::LIST_KIND_X)), top, 1, kRows, 0x2000 | kKindTiles, kKindRecord);
	call_routine(FIX_CURSOR, r, bus);
}

void gift_step(Bus &bus, Regs &r)
{
	enum : uint32_t {
		PAD_B = 0x2008FB, PAD_A = 0x200900, PAD_LEFT_RIGHT = 0x2008C5,  // Z clear / carry set: pressed
		GIFT_ROOM = 0x252A7D,    // A = 0xFF: card WA is not chosen yet and 6 kinds already are
		KINDS_LEFT = 0x252A3B,   // counts the kinds chosen (+0x52), draws 6 - that at tile 0x1F0
		SOUND = 0x207A09, KINDS_RECORD = 0x24B2E1,
	};
	ListScreen s(bus, r.xiz);
	Ref<uint8_t> blink_timer(bus, r.xiz + 0x0E), blink_off(bus, r.xiz + 0x0F);
	bus.charge(92);  // cf2-fntest (card_gift): ROM 316 states per entry
	// B: the row is drawn again; A: the count kept at +0x51; LEFT/RIGHT: one copy
	// more or less, 0 to the copies owned, at most 6 kinds of card
	enum { NONE, SET, REDRAW } act = NONE;
	call_routine(PAD_B, r, bus);
	if (!(r.f & FLAG_Z)) {
		blink_timer = 0;
		blink_off = 0;
		act = REDRAW;
	} else {
		call_routine(PAD_A, r, bus);
		if (!(r.f & FLAG_Z)) {
			call_routine(CURSOR_CARD, r, bus);
			set_lo16(r.xde, lo16(r.xwa));
			set_byte0(r.xhl, bus.read8(r.xiz + 0x51));
			blink_timer = 0;
			blink_off = 0;
			act = SET;
		} else {
			call_routine(PAD_LEFT_RIGHT, r, bus);  // C = +1 / -1
			if (r.carry()) {
				call_routine(CURSOR_CARD, r, bus);
				set_lo16(r.xde, lo16(r.xwa));
				call_routine(GIFT_ROOM, r, bus);
				if (byte0(r.xwa) == 0) {
					r.xix = kInDeck;
					const uint8_t l = uint8_t(bus.read8(r.xix + int16_t(lo16(r.xde))) + byte0(r.xbc));
					set_byte0(r.xhl, l);
					if (l == 0xFF)
						return;
					r.xiy = kOwned;
					if (l > bus.read8(r.xiy + int16_t(lo16(r.xde))))
						return;
					wa(r, 0x4005);
					call_routine(SOUND, r, bus);
					act = SET;
				}
			}
		}
	}
	if (act == SET) {
		r.xix = kInDeck;
		bus.write8(r.xix + int16_t(lo16(r.xde)), byte0(r.xhl));
		call_routine(KINDS_LEFT, r, bus);
		r.xiy = KINDS_RECORD;
		call_routine(0x200919, r, bus);
		blink_timer = 0;
		blink_off = 0;
		act = REDRAW;
	}
	// the cursor's row blinks: drawn for 17 ticks, blank for 17
	if (act == REDRAW || blink_timer == 0) {
		const uint8_t name_tiles = uint8_t(layout::get(layout::LIST_NAME_TILES));
		const uint16_t counts = count_tiles(name_tiles, kListCountTilesMoved);
		call_routine(CURSOR_CARD, r, bus);
		set_lo16(r.xde, uint16_t(lo16(r.xwa) - s.first_card));
		bc(r, bus.read8(r.xiz + 0x38));
		const uint16_t row_bc = lo16(r.xbc), de = lo16(r.xde);
		if (blink_off == 0) {
			chosen_count_cell(bus, r, counts);
			name_cell(bus, r, name_tiles);
			call_routine(KIND_CELL, r, bus);
		} else {
			bc(r, uint16_t(byte0(row_bc) * kCountWidth + counts));
			h(r, kCountWidth);
			fill_tiles(bus, r, 0x40);
			set_lo16(r.xde, de);
			bc(r, uint16_t(byte0(row_bc) * name_tiles + kNameTiles));
			h(r, name_tiles);
			fill_tiles(bus, r, 0x40);
			set_lo16(r.xde, de);
			bc(r, uint16_t(byte0(row_bc) + kKindTiles));
			wa(r, 0x20);
			h(r, 1);
			fill_tiles(bus, r, 0x20);
			set_lo16(r.xde, de);
			bc(r, row_bc);
		}
	}
	blink_timer = uint8_t(blink_timer + 1);
	if (blink_timer <= 0x10)
		return;
	blink_timer = 0;
	blink_off = uint8_t(blink_off ^ 1);
}

uint32_t number_text(Bus &bus, uint32_t buf, uint16_t value, uint8_t width, bool big)
{
	bus.charge(560);
	const uint8_t digit0 = big ? 0x30 : 0x10, blank = big ? 0x40 : 0x20;
	uint32_t p = buf;
	bool started = false;
	for (uint16_t d : { 10000, 1000, 100, 10 }) {
		const uint8_t q = uint8_t(value / d);
		value = uint16_t(value % d);
		if (q || started) {
			started = true;
			bus.write8(p++, uint8_t(q + digit0));
		} else {
			bus.write8(p++, blank);
		}
	}
	bus.write8(p++, uint8_t(value + digit0));
	bus.write8(p, 0);
	// keep the last `width` characters and the 0 (a forward byte copy, as LDIR)
	const uint8_t w = width & 7;
	const uint32_t from = ((buf + 5) & 0xFFFF0000u) | uint16_t(buf + 5 - w);  // `sub IY,BC` is 16-bit
	for (uint32_t i = 0; i <= w; ++i)
		bus.write8(buf + i, bus.read8(from + i));
	return buf + w;
}

} // namespace cf2::game::screens
