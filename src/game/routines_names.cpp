// SPDX-License-Identifier: MIT
// The name entry screen (player name, deck names): readable versions of its
// ROM routines, with the ROM's register results, and the language pack's
// screen (names.h) when the pack has a "name_entry" object.
//
// The screen is three tasks under the name entry task (created by 0x2477FA,
// record "E" below; its +0x52 = mode): the grid cursor (0x250613), the page
// line cursor (0x250725) and the editor (0x250850, record "ED", its +0x0C =
// E). The cursor tasks report to E: +0x55 = 1 when A was pressed on the
// grid, +0x56 the grid cell, +0x57 = 1 when A was pressed on the page line,
// +0x58 its item (0 next page, 1 previous page, 2 end); E's +0x54 is the page.
// ED: +0x50 = cursor (characters entered), +0x52 = the mode's maximum, +0x58
// bit 4 = B on an empty name cancels (deck names), +0x6C/+0x76 = page and cell
// offset of each character (for the voicing marks). Evidence:
// docs/notes-game.md (names worker, 2026-11-22), docs/notes-gfx.md.
#include "names.h"
#include "routines.h"

namespace cf2::game {

namespace {

constexpr uint8_t kAllFlags = 0xff;

constexpr uint32_t kBuffer = names::kBuffer;
constexpr uint32_t kPages = 0x2479F8;       // u32 per page: its grid string (rows of 17, 0B between)
constexpr uint32_t kVoiced = 0x247A08;      // u32 per page: the voiced (dakuten) forms, same cells
constexpr uint32_t kSemiVoiced = 0x247A18;  // u32 per page: the semi-voiced (handakuten) forms
constexpr uint32_t kAllBlocks = 0x247A28;   // the 7 grid strings (3 per kana page, ABC), 0xFFFFFFFF
constexpr uint32_t kLimits = 0x2477D1;      // bytes per mode: 5, 10, 4, 5
constexpr uint32_t kUnderlines = 0x250A26;  // u16 per mode: offset of its display list (the name's underline)
constexpr uint8_t kVoicedCell = 0x45, kSemiVoicedCell = 0x46;  // offsets of the ゛ ゜ cells
constexpr uint8_t kNoForm = 0x40;           // in a voicing table: this character has no such form
constexpr uint8_t kRowCells = 17;
constexpr uint32_t kDefaultName = 0x0BB9;   // text id of the first default name (speaker names)

// The ROM's buffer redraw: draw_text(XDE = 0x6516, QWA = colours 1/3, BC =
// tile 0x88, HL = 10 tiles in rows of 10).
void draw_buffer(Regs &r, Bus &bus)
{
	r.xix = kBuffer;
	r.xde = r.xix;
	set_hi16(r.xwa, 0x0103);
	set_lo16(r.xbc, 0x0088);
	set_lo16(r.xhl, 0x0a0a);
	call_routine(0x205FE2, r, bus);  // text.draw_text
}

uint32_t parent_of(const Regs &r, Bus &bus) { return bus.read16(r.xiz + 0x0C); }

// 0x2509D0 (ED): puts the name on the map: the mode's underline (display list
// at 0x250A26 + offset) and, when the name is not empty, C = its length in
// tiles from tile 0x88 at cell (2, 2) (fill_run, 1 row). The ROM counts the
// buffer's bytes (at most 11, B counting down from 0x0B). With a pack, C = the
// tiles the drawn name takes, and ED's cursor (+0x50) is set to it, so the
// ROM's cursor code puts the cursor after the drawn name.
void run_place(Regs &r, Bus &bus)
{
	r.xiy = parent_of(r, bus);
	set_lo16(r.xwa, uint16_t(bus.read8(r.xiy + 0x52) & 3));
	set_lo16(r.xwa, uint16_t(lo16(r.xwa) * 2));
	r.xix = kUnderlines;
	set_lo16(r.xwa, bus.read16(r.xix + lo16(r.xwa)));
	r.xix += uint32_t(int32_t(int16_t(lo16(r.xwa))));
	r.xiy = r.xix;
	bus.call_rom(0x200919, r);  // display command list (not rewritten)
	r.xix = kBuffer;
	uint8_t b = 0x0B, c = 0;
	for (;;) {
		const uint8_t v = bus.read8(r.xix++);
		if (!v)
			break;
		++c;
		if (--b == 0)
			break;
	}
	if (const name_entry::Pack *pack = names::pack()) {
		const uint8_t bytes = c;
		c = uint8_t(names::buffer_tiles(bus, *pack));
		// a full name (all the mode's bytes used) reports the maximum, so the grid
		// cursor goes to END as the ROM's does (0x250674)
		const uint8_t max = bus.read8(r.xiz + 0x52);
		bus.write8(r.xiz + 0x50, bytes >= max ? max : c);
	}
	set_byte1(r.xbc, b);
	set_byte0(r.xbc, c);
	bus.charge(60 + 30 * c);
	if (!c)
		return;
	set_hi16(r.xde, 0x0088);
	set_lo16(r.xde, 0x0088);
	set_lo16(r.xwa, 0x0202);
	set_byte1(r.xbc, 1);
	set_byte1(r.xhl, 0);
	call_routine(0x200A31, r, bus);  // display.fill_run
}

// 0x25098F (ED, reached from 0x2508AB when A was not pressed on the grid): B
// takes back the last character; B on an empty name cancels the entry when
// ED's +0x58 bit 4 is set (E's +0x37 = 2).
void erase(Regs &r, Bus &bus)
{
	bus.charge(60);
	if (!(bus.read8(0x4FDB) & 0x20))  // 0x200900: B pressed this frame
		return;
	const uint8_t len = bus.read8(r.xiz + 0x50);
	if (len == 0) {
		if (!(bus.read8(r.xiz + 0x58) & 0x10))
			return;
		r.xiy = parent_of(r, bus);
		bus.write8(r.xiy + 0x37, 2);
		return;
	}
	if (const name_entry::Pack *pack = names::pack()) {
		names::erase(bus, *pack, bus.read8(r.xiz + 0x52));
	} else {
		bus.write8(r.xiz + 0x50, uint8_t(len - 1));
		set_byte0(r.xwa, uint8_t(len - 1));
		bus.write8(kBuffer + byte0(r.xwa), 0);
	}
	draw_buffer(r, bus);
	run_place(r, bus);
}

// 0x2508AB (ED, every frame): A on a grid cell enters its character. The cell
// B (0-67) is the byte at B + B / 17 of the page's string (rows end in 0B).
// The voicing cells (0x45, 0x46) on the kana pages replace the last character
// by its form in the voicing table, when it has one; any other cell stores
// its byte at the cursor (the last byte again when the name is full) and
// moves the cursor on. A pack's grid enters its characters (names::type).
void run_select(Regs &r, Bus &bus)
{
	r.xiy = parent_of(r, bus);
	if (bus.read8(r.xiy + 0x55) != 1) {
		erase(r, bus);
		return;
	}
	bus.charge(120);
	bus.write8(r.xiz + 0x5E, 0);
	const uint8_t cell = bus.read8(r.xiy + 0x56);
	const uint8_t page = bus.read8(r.xiy + 0x54);
	if (const name_entry::Pack *pack = names::pack()) {
		if (names::type(bus, *pack, pack->cell(page, cell), bus.read8(r.xiz + 0x52))) {
			draw_buffer(r, bus);
			run_place(r, bus);
		}
		return;
	}
	// `div A,0x11` on WA = cell: W = cell % 17, A = cell / 17
	set_byte1(r.xwa, uint8_t(cell % kRowCells));
	uint8_t b = uint8_t(cell + cell / kRowCells);
	set_byte0(r.xwa, page);
	set_byte1(r.xbc, b);
	if (page != 2 && (b == kVoicedCell || b == kSemiVoicedCell)) {
		r.xiy = b == kVoicedCell ? kVoiced : kSemiVoiced;
		uint8_t len = bus.read8(r.xiz + 0x50);
		set_byte0(r.xwa, len);
		if (len == 0)
			return;
		const uint8_t at = uint8_t(len - 1);
		set_byte0(r.xwa, at);
		r.xde = r.xiz + 0x6C;
		const uint8_t base_page = bus.read8(r.xde + at);
		set_lo16(r.xde, uint16_t(base_page * 4));
		r.xiy = bus.read32(r.xiy + lo16(r.xde));
		r.xde = r.xiz + 0x76;
		const uint8_t offset = bus.read8(r.xde + at);
		set_byte0(r.xde, offset);
		b = bus.read8(r.xiy + int8_t(offset));
		set_byte1(r.xbc, b);
		if (b == kNoForm)
			return;
		bus.write8(kBuffer + at, b);
		draw_buffer(r, bus);
		run_place(r, bus);
		return;
	}
	// store at the cursor, or over the last character when the name is full
	const uint8_t max = bus.read8(r.xiz + 0x52);
	uint8_t at = bus.read8(r.xiz + 0x50);
	if (at >= max)
		at = uint8_t(max - 1);
	set_byte0(r.xhl, at);
	bus.write8(r.xiz + 0x6C + int8_t(at), page);
	bus.write8(r.xiz + 0x76 + int8_t(at), b);
	r.xde = r.xiz + 0x76;
	set_lo16(r.xwa, uint16_t(page * 4));
	r.xiy = bus.read32(kPages + lo16(r.xwa));
	b = bus.read8(r.xiy + int8_t(b));
	set_byte1(r.xbc, b);
	bus.write8(kBuffer + at, b);
	draw_buffer(r, bus);
	run_place(r, bus);
	const uint8_t len = bus.read8(r.xiz + 0x50);
	set_byte0(r.xwa, bus.read8(r.xiz + 0x52));
	if (len != byte0(r.xwa))
		bus.write8(r.xiz + 0x50, uint8_t(len + 1));
}

// 0x247931 (E, every frame from 0x2478D6): A on "next page" / "previous
// page" turns the page (3 pages, wrapping) and draws the new grid (tile 0x98,
// 68 tiles in rows of 17) and its page line (text 19 + page at tile 0xF0, 16
// tiles). With a pack: its pages and labels.
void run_page(Regs &r, Bus &bus)
{
	bus.charge(20);
	if (bus.read8(r.xiz + 0x57) != 1)
		return;
	const uint8_t item = bus.read8(r.xiz + 0x58);
	if (item > 1)
		return;
	const name_entry::Pack *pack = names::pack();
	const int pages = pack ? pack->page_count() : 3;
	int page = bus.read8(r.xiz + 0x54);
	page = item == 0 ? (page + 1 >= pages ? 0 : page + 1) : (page - 1 < 0 ? pages - 1 : page - 1);
	bus.write8(r.xiz + 0x54, uint8_t(page));
	if (pack) {
		names::draw_grid(bus, *pack, page);
		names::draw_labels(bus, *pack, page);
		return;
	}
	r.xix = kPages;
	set_lo16(r.xwa, uint16_t(page * 4));
	r.xde = bus.read32(r.xix + lo16(r.xwa));
	set_hi16(r.xwa, 0x0103);
	set_lo16(r.xbc, 0x0098);
	set_lo16(r.xhl, 0x4411);
	call_routine(0x205FE2, r, bus);  // text.draw_text
	set_lo16(r.xwa, uint16_t(bus.read8(r.xiz + 0x54) + 0x13));
	set_hi16(r.xwa, 0x0103);
	set_lo16(r.xbc, 0x00F0);
	set_lo16(r.xhl, 0x1010);
	call_routine(0x205FDD, r, bus);  // text.draw_text_id
}

// 0x2477A1 (E): the name's length for "end": the mode's maximum (0x2477D1)
// less the 00 and blank (0x40) bytes at its end -> B. XIX is left at the
// last byte looked at.
void run_length(Regs &r, Bus &bus)
{
	uint8_t b = uint8_t(bus.read8(r.xiz + 0x52) & 3);
	r.xix = kLimits;
	b = bus.read8(r.xix + b);
	r.xix = kBuffer + b;
	bus.charge(40);
	set_byte1(r.xbc, b);
	for (; b; --b) {
		bus.charge(14);
		if (bus.read8(--r.xix) != 0) {
			++r.xix;
			for (; b; --b) {
				bus.charge(14);
				if (bus.read8(--r.xix) != 0x40)
					break;
			}
			break;
		}
	}
	set_byte1(r.xbc, b);
}

// 0x2477D5 (the story task): copies the entered name (B = its length, from
// its +0x53) to the player's name at RAM 0x42C0: 5 bytes, 00-padded, 00 at
// 0x42C5. With a pack, the tag at 0x42C6 marks it as typed with the pack.
void run_store_player(Regs &r, Bus &bus)
{
	r.xix = kBuffer;
	r.xiy = names::kPlayerName;
	uint8_t b = bus.read8(r.xiz + 0x53);
	uint8_t c = 5;
	bus.charge(110);
	for (;;) {
		set_byte0(r.xwa, bus.read8(r.xix++));
		bus.write8(r.xiy++, byte0(r.xwa));
		if (--c == 0)
			break;
		if (--b == 0) {
			do
				bus.write8(r.xiy++, 0);
			while (--c);
			break;
		}
	}
	bus.write8(r.xiy, 0);
	set_byte1(r.xbc, b);
	set_byte0(r.xbc, c);
	if (const name_entry::Pack *pack = names::pack())
		names::tag_player(bus, *pack);
}

// 0x247765 (the story task): clears the buffer (11 bytes) and copies the
// default name into it: speaker name 3001 + (+0x50 & 1) + RAM 0x5AF0, at most
// 10 bytes. With a pack: that name's translation, if the pack can store it.
void run_default_name(Regs &r, Bus &bus)
{
	r.xix = kBuffer;
	for (int i = 0; i < 11; ++i)
		bus.write8(r.xix++, 0);
	set_byte1(r.xbc, 0);
	bus.charge(260);
	set_lo16(r.xwa, uint16_t(kDefaultName + uint8_t((bus.read8(r.xiz + 0x50) & 1) + bus.read8(0x5AF0))));
	call_routine(0x2067FF, r, bus);  // text.string_address -> XDE
	r.xiy = r.xde;
	r.xix = kBuffer;
	if (const name_entry::Pack *pack = names::pack()) {
		names::default_name(bus, *pack, r.xde, 5);  // the player name's limit (mode 0)
		return;
	}
	uint16_t bc = 10;
	for (;;) {
		set_byte0(r.xwa, bus.read8(r.xiy++));
		if (byte0(r.xwa) == 0)
			break;
		bus.write8(r.xix++, byte0(r.xwa));
		if (--bc == 0)
			break;
	}
	set_lo16(r.xbc, bc);
}

// 0x250A46 (ED, when it opens): for each character of the buffer, the page
// and cell offset it came from (+0x6C, +0x76), found by looking it up in the
// 7 grid strings (page = string / 3), so the voicing marks work on a name
// that was not typed in this session.
void run_find_cells(Regs &r, Bus &bus)
{
	bus.write8(r.xiz + 0x76, 0);
	r.xix = kBuffer;
	uint8_t b = 0;
	set_byte1(r.xbc, b);
	for (;;) {
		const uint8_t a = bus.read8(r.xix++);
		set_byte0(r.xwa, a);
		if (a == 0)
			return;
		r.xhl = kAllBlocks;
		uint8_t w = 0;
		uint8_t c = 0;
		uint8_t e = 0;
		for (;;) {
			e = uint8_t(w / 3);
			set_lo16(r.xde, uint16_t(uint16_t(w % 3) << 8 | e));
			r.xiy = bus.read32(r.xhl);
			r.xhl += 4;
			if (r.xiy == 0xFFFFFFFF) {
				set_byte1(r.xwa, w);
				return;
			}
			bus.charge(40);
			bool found = false;
			for (c = 0; c < 0x48; ++c) {
				bus.charge(17);
				if (bus.read8(r.xiy++) == a) {
					found = true;
					break;
				}
			}
			set_byte0(r.xbc, c);
			if (found)
				break;
			++w;
		}
		set_byte1(r.xwa, w);
		bus.write8(r.xiz + 0x6C + b, e);
		bus.write8(r.xiz + 0x76 + b, c);
		++b;
		set_byte1(r.xbc, b);
		r.xiy = r.xiz + 0x76;
		if (b >= 0x0A)
			return;
	}
}

} // namespace

const std::vector<Routine> &name_routines()
{
	static const std::vector<Routine> kNames = {
		{ 0x2508AB, "names.select", "names", run_select, { .f = kAllFlags }, "name entry: A on a grid cell types it (voicing marks), else B deletes" },
		{ 0x2509D0, "names.place", "names", run_place, { .f = kAllFlags }, "name entry: the name's underline and tiles on the map" },
		{ 0x247931, "names.page", "names", run_page, { .f = kAllFlags }, "name entry: next/previous page, draw the grid and page line" },
		{ 0x2477A1, "names.length", "names", run_length, { .f = kAllFlags }, "name entry: the name's length without trailing blanks -> B" },
		{ 0x2477D5, "names.store_player", "names", run_store_player, { .f = kAllFlags }, "name entry: the name into the player's name (RAM 0x42C0)" },
		{ 0x247765, "names.default", "names", run_default_name, { .f = kAllFlags }, "name entry: the default name (speaker name 3001+) into the buffer" },
		{ 0x250A46, "names.find_cells", "names", run_find_cells, { .f = kAllFlags }, "name entry: page and cell of each character of the buffer" },
	};
	return kNames;
}

} // namespace cf2::game
