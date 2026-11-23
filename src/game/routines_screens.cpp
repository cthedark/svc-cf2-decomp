// SPDX-License-Identifier: MIT
// Register shims for the card list cells (screens.h). The cells are called in
// a loop that keeps BC (row), DE (card index in the tab) and XIZ (the screen's
// record) and pushes WA around them; what else they leave flows on into later
// code, so they leave every register as the ROM cell does. Each cell calls the
// readable versions of the ROM routines it calls (call_routine), with the
// registers the ROM sets up, so their register results carry through as well.
// Evidence: docs/notes-game.md (2026-11-22).
#include "routines.h"
#include "screens.h"

namespace cf2::game {

namespace {

using namespace screens;

constexpr uint8_t kAllFlags = 0xff;
constexpr uint32_t kTextColours = 0x01030000;  // QWA = paper 1, ink 3

uint16_t card_of(const Regs &r, Bus &bus) { return uint16_t(lo16(r.xde) + ListScreen(bus, r.xiz).first_card); }
// `mul C,n`: BC = C * n (the byte C, 16-bit result).
uint16_t mul_c(const Regs &r, uint8_t n) { return uint16_t(byte0(r.xbc) * n); }

// 0x2182B1: XWA = value (16 bits used), XHL = buffer, C = width, B != 0: big
// digits. Out: XHL = buffer + width; everything else saved and restored.
void run_number_text(Regs &r, Bus &bus)
{
	r.xhl = number_text(bus, r.xhl, lo16(r.xwa), byte0(r.xbc), byte1(r.xbc) != 0);
}

// 0x2522AD: the name cell of row C: card name in tiles 0x160 + 8 * row.
void run_name_cell(Regs &r, Bus &bus)
{
	const uint32_t bc = r.xbc, de = r.xde;
	set_lo16(r.xwa, card_of(r, bus));
	set_lo16(r.xbc, uint16_t(mul_c(r, 8) + 0x160));
	r.xwa = kTextColours | lo16(r.xwa);
	set_byte1(r.xhl, 8);
	call_routine(0x206651, r, bus);  // text.draw_card_name
	set_lo16(r.xbc, lo16(bc));  // push/pop BC, DE: 16 bits
	set_lo16(r.xde, lo16(de));
}

// 0x252315: WA = copies of the row's card in the deck being built (A, W = 0).
void run_in_deck_count(Regs &r, Bus &bus)
{
	const uint16_t card = card_of(r, bus);
	r.xix = 0x510E;
	set_lo16(r.xwa, bus.read8(r.xix + int16_t(card)));
	bus.charge(40);
}

// 0x2522C9: the count cell of row C: "in deck/owned" (2 + 1 + 2 tiles) at tiles
// 0x1A0 + 5 * row.
void run_count_cell(Regs &r, Bus &bus)
{
	const uint32_t bc = r.xbc, de = r.xde;
	run_in_deck_count(r, bus);
	set_lo16(r.xbc, 0xFF02);  // width 2, big digits
	r.xhl = kScratch;
	run_number_text(r, bus);
	bus.write8(r.xhl, 0x2F);  // '/'
	r.xhl += 1;
	r.xix = uint16_t(kOwned + ListScreen(bus, r.xiz).first_card);
	set_lo16(r.xwa, uint8_t(bus.read8(r.xix + int16_t(lo16(r.xde))) & 0x7F));
	set_lo16(r.xbc, 0xFF02);
	run_number_text(r, bus);
	set_lo16(r.xbc, lo16(bc));
	set_lo16(r.xbc, uint16_t(mul_c(r, 5) + 0x1A0));
	r.xde = kScratch;
	r.xwa = kTextColours | lo16(r.xwa);
	set_lo16(r.xhl, 0x0505);  // 5 tiles, rows of 5
	call_routine(0x205FE2, r, bus);  // text.draw_text
	set_lo16(r.xde, lo16(de));  // 16-bit pops
	set_lo16(r.xbc, lo16(bc));
}

// 0x252326: the kind cell of row C: the ability kind icon at tile 0x1E0 + row.
void run_kind_cell(Regs &r, Bus &bus)
{
	const uint32_t bc = r.xbc, de = r.xde;
	set_lo16(r.xwa, card_of(r, bus));
	call_routine(0x2518B1, r, bus);  // card.record -> XHL
	r.xhl += 0x23;
	set_byte0(r.xwa, uint8_t(bus.read8(r.xhl) & 3));
	r.xix = kKindGlyphs;
	set_byte0(r.xwa, bus.read8(r.xix + byte0(r.xwa)));
	r.xhl = kScratch;
	bus.write8(kScratch, byte0(r.xwa));
	bus.write8(kScratch + 1, 0);
	r.xhl = kScratch + 2;
	set_lo16(r.xbc, uint16_t(mul_c(r, 1) + 0x1E0));
	r.xde = kScratch;
	r.xwa = kTextColours | lo16(r.xwa);
	set_byte1(r.xhl, 1);
	call_routine(0x206425, r, bus);  // text.draw_plain
	set_lo16(r.xde, lo16(de));  // 16-bit pops
	set_lo16(r.xbc, lo16(bc));
}

// 0x2533B3: records row C's card in the item list (+0x12 of the record at +0x32).
void run_row_item(Regs &r, Bus &bus)
{
	ListScreen s(bus, r.xiz);
	r.xix = uint32_t(s.items_ptr) + 0x12;
	set_lo16(r.xwa, card_of(r, bus));
	bus.write16(r.xix + int16_t(uint16_t(lo16(r.xbc) * 2)), lo16(r.xwa));
	bus.charge(60);
}

// 0x2533CA / 0x2533D4: the row count (+0x53 of the record at +0x30) = 0 / += 1.
void run_rows_reset(Regs &r, Bus &bus)
{
	r.xiy = ListScreen(bus, r.xiz).rows_ptr;
	bus.write8(r.xiy + 0x53, 0);
	bus.charge(30);
}
void run_rows_add(Regs &r, Bus &bus)
{
	r.xiy = ListScreen(bus, r.xiz).rows_ptr;
	bus.write8(r.xiy + 0x53, uint8_t(bus.read8(r.xiy + 0x53) + 1));
	bus.charge(30);
}

// 0x251E76: every register as the ROM leaves it (it ends with ROM helper
// 0x2533DD on the registers the loop left).
void run_list_page(Regs &r, Bus &bus) { list_page(bus, r); }
void run_album_page(Regs &r, Bus &bus) { album_page(bus, r); }

} // namespace

const std::vector<Routine> &screen_routines()
{
	static const std::vector<Routine> kScreens = {
		{ 0x2182B1, "list.number_text", "list", run_number_text, { .f = kAllFlags }, "XWA as decimal into XHL, width C, B: big digits" },
		{ 0x2522AD, "list.name_cell", "list", run_name_cell, { .f = kAllFlags }, "card list row C: name cell" },
		{ 0x252315, "list.in_deck_count", "list", run_in_deck_count, { .f = kAllFlags }, "card list row: copies in the deck -> WA" },
		{ 0x2522C9, "list.count_cell", "list", run_count_cell, { .f = kAllFlags }, "card list row C: in deck / owned cell" },
		{ 0x252326, "list.kind_cell", "list", run_kind_cell, { .f = kAllFlags }, "card list row C: ability kind icon" },
		{ 0x2533B3, "list.row_item", "list", run_row_item, { .f = kAllFlags }, "card list: row C's card into the item list" },
		{ 0x2533CA, "list.rows_reset", "list", run_rows_reset, {}, "card list: row count = 0" },
		{ 0x2533D4, "list.rows_add", "list", run_rows_add, { .f = kAllFlags }, "card list: row count + 1" },
		{ 0x251E76, "list.page", "list", run_list_page, { .f = kAllFlags }, "card list: draw a page of rows, cells on the map (layout card_list.*)" },
		{ 0x25253F, "list.album_page", "list", run_album_page, { .f = kAllFlags }, "card album: draw a page of rows, cells on the map (layout card_album.*)" },
	};
	return kScreens;
}

} // namespace cf2::game
