// SPDX-License-Identifier: MIT
// Card list display order and paging (card_sort.h). The routines leave every
// register as the ROM's do, because the list screen's task steps pass them on;
// the register effects of each loop are written out where they happen.
// Evidence: docs/notes-game.md (2026-11-22, wave 6, cards worker).
#include "card_sort.h"

#include "routines.h"
#include "screens.h"

namespace cf2::game::card_sort {

namespace {

constexpr uint32_t kSeen = screens::kSeen;  // 0x550E + card: bit 7 = seen
constexpr uint32_t kOwned = screens::kOwned;
constexpr uint32_t kRecordTable = 0x280000;
constexpr uint32_t kSortTail = 0x2534AF;  // the sort label and mode icon (ROM, inside 0x25347A)
constexpr uint32_t kClampPage = 0x252273;
constexpr uint32_t kTabFirst = 0x25345A;  // u16 per tab: its first card number
constexpr uint32_t kPageRecord = 0x253437;  // the page number on the map: (18, 2), 2 tiles
constexpr uint16_t kPageTiles = 0x1E8;

uint8_t tab(Bus &bus, const Regs &r) { return bus.read8(r.xiz + 0x46); }
uint16_t first_card(Bus &bus, const Regs &r) { return bus.read16(r.xiz + 0x44); }
void inc_wa(Regs &r) { set_lo16(r.xwa, uint16_t(lo16(r.xwa) + 1)); }

// The end of every mode but 0: the unseen cards in number order. BC = QDE (the
// tab size), A counts from 0; XIY walks the seen flags from the tab's first.
void unseen_after(Bus &bus, Regs &r)
{
	set_lo16(r.xbc, hi16(r.xde));
	set_byte0(r.xwa, 0);
	do {
		bus.charge(30);
		const bool seen = bus.read8(r.xiy) & 0x80;
		r.xiy += 1;
		if (!seen)
			bus.write8(r.xix++, byte0(r.xwa));
		set_byte0(r.xwa, uint8_t(byte0(r.xwa) + 1));
		set_lo16(r.xbc, uint16_t(lo16(r.xbc) - 1));
	} while (lo16(r.xbc));
}

// Modes 1-4: the seen cards whose record byte `field` equals C, for C from
// `from` down to 1 (`to_zero` false: the BP mode) or 0, each value in number
// order; then the unseen ones. The prologue's register order is the ROM's: the
// SP mode sets C before the tab size, the others after.
void by_field(Bus &bus, Regs &r, uint8_t field, uint8_t from, bool to_zero, bool c_first)
{
	bus.charge(80);
	if (c_first)
		set_byte0(r.xbc, from);
	r.xhl = kTabSizes;
	set_byte0(r.xde, uint8_t(tab(bus, r) * 2));
	set_lo16(r.xde, bus.read16(r.xhl + int8_t(byte0(r.xde))));
	set_hi16(r.xde, lo16(r.xde));  // QDE = the tab size
	if (!c_first)
		set_byte0(r.xbc, from);
	r.xix = kOrder;
	r.xiy = kSeen;
	set_lo16(r.xwa, first_card(bus, r));
	r.xiy += int16_t(lo16(r.xwa));
	set_lo16(r.xwa, uint16_t(lo16(r.xwa) << 2));
	set_hi16(r.xwa, lo16(r.xwa));  // QWA = 4 * first card: its record pointer's offset
	const uint32_t saved_iz = r.xiz;
	r.xiz = kRecordTable;
	do {
		set_lo16(r.xhl, hi16(r.xde));
		set_hi16(r.xbc, lo16(r.xhl));  // QBC = cards to look at
		set_lo16(r.xde, hi16(r.xwa));  // DE = offset of the tab's first record pointer
		set_lo16(r.xwa, 0);
		do {
			bus.charge(60);
			if (bus.read8(r.xiy + int16_t(lo16(r.xwa))) & 0x80) {
				r.xhl = bus.read32(r.xiz + int16_t(lo16(r.xde)));
				if (bus.read8(r.xhl + field) == byte0(r.xbc))
					bus.write8(r.xix++, byte0(r.xwa));
			}
			inc_wa(r);
			set_lo16(r.xde, uint16_t(lo16(r.xde) + 4));
			set_hi16(r.xbc, uint16_t(hi16(r.xbc) - 1));
		} while (hi16(r.xbc));
		set_byte0(r.xbc, uint8_t(byte0(r.xbc) - 1));
	} while (to_zero ? !(byte0(r.xbc) & 0x80) : byte0(r.xbc) != 0);
	r.xiz = saved_iz;
	unseen_after(bus, r);
}

} // namespace

void by_number(Bus &bus, Regs &r)
{
	bus.charge(40);
	r.xiy = kTabSizes;
	set_byte0(r.xbc, uint8_t(tab(bus, r) * 2));
	set_lo16(r.xbc, bus.read16(r.xiy + int8_t(byte0(r.xbc))));
	r.xix = kOrder;
	set_byte0(r.xwa, 0);
	do {
		bus.charge(12);
		bus.write8(r.xix++, byte0(r.xwa));
		set_byte0(r.xwa, uint8_t(byte0(r.xwa) + 1));
		set_lo16(r.xbc, uint16_t(lo16(r.xbc) - 1));
	} while (lo16(r.xbc));
}

void seen_then_unseen(Bus &bus, Regs &r)
{
	bus.charge(60);
	r.xiy = kTabSizes;
	set_byte0(r.xbc, uint8_t(tab(bus, r) * 2));
	set_lo16(r.xbc, bus.read16(r.xiy + int8_t(byte0(r.xbc))));
	set_hi16(r.xde, lo16(r.xbc));  // QDE = the tab size
	r.xix = kOrder;
	r.xiy = kSeen;
	set_lo16(r.xwa, first_card(bus, r));
	r.xiy += int16_t(lo16(r.xwa));
	set_lo16(r.xwa, 0);
	do {
		bus.charge(30);
		if (bus.read8(r.xiy + int16_t(lo16(r.xwa))) & 0x80)
			bus.write8(r.xix++, byte0(r.xwa));
		inc_wa(r);
		set_lo16(r.xbc, uint16_t(lo16(r.xbc) - 1));
	} while (lo16(r.xbc));
	unseen_after(bus, r);
}

void by_bp(Bus &bus, Regs &r)
{
	const uint8_t t = tab(bus, r);
	if (t == 2 || t == 3) {  // AC / RE: no BP
		seen_then_unseen(bus, r);
		return;
	}
	by_field(bus, r, 0x28, 15, false, false);
}

void by_sp(Bus &bus, Regs &r)
{
	const uint8_t t = tab(bus, r);
	by_field(bus, r, 0x29, t == 2 ? 15 : t == 3 ? 10 : 6, true, true);
}

void by_kind(Bus &bus, Regs &r) { by_field(bus, r, 0x23, 3, true, false); }
void by_rarity(Bus &bus, Regs &r) { by_field(bus, r, 0x20, 4, true, false); }

void sort(Bus &bus, Regs &r)
{
	Ref<uint8_t> mode(bus, r.xiz + 0x4B);  // bit 7: sort needed
	bus.charge(20);
	if (!(mode & 0x80))
		return;
	// clear the display order (200 bytes)
	r.xiy = kOrder;
	set_byte0(r.xbc, 0x32);
	r.xwa = 0;
	do {
		bus.write32(r.xiy, 0);
		r.xiy += 4;
		bus.charge(30);
		set_byte0(r.xbc, uint8_t(byte0(r.xbc) - 1));
	} while (byte0(r.xbc));
	uint8_t m = mode & 0x0F;
	if (m > 4)
		m = 0;
	mode = m;
	set_lo16(r.xwa, m);
	r.xiy = kSortModes;
	set_lo16(r.xwa, uint16_t(m * 4));
	r.xiy = bus.read32(r.xiy + int16_t(lo16(r.xwa)));
	call_routine(r.xiy, r, bus);
	// The rest of 0x25347A is ROM code with no readable version; it runs in
	// this routine's own frame (no return address of its own), so it is called
	// with the stack pointer above this routine's return address, whose slot
	// the call borrows and gets back: the callee's frames then sit where the
	// ROM's do.
	const uint32_t sp = r.xsp, ret = bus.read32(sp);
	r.xsp = sp + 4;
	bus.call_rom(kSortTail, r);
	bus.write32(sp, ret);
	r.xsp = sp;
}

void tab_first(Bus &bus, Regs &r)
{
	bus.charge(40);
	set_lo16(r.xwa, uint16_t(tab(bus, r) * 2));
	r.xiy = kTabFirst;
	set_lo16(r.xwa, bus.read16(r.xiy + int16_t(lo16(r.xwa))));
	bus.write16(r.xiz + 0x44, lo16(r.xwa));
}

void page_number(Bus &bus, Regs &r)
{
	bus.charge(150);
	set_lo16(r.xwa, 0x20);
	set_lo16(r.xbc, kPageTiles);
	set_byte1(r.xhl, 5);  // blanks 5 tiles, draws into 2
	screens::fill_glyph(bus, r, 0x20, 118);
	set_lo16(r.xwa, uint8_t(bus.read8(r.xiz + 0x47) + 1));
	set_lo16(r.xbc, 2);  // width 2, small digits
	r.xhl = screens::kScratch;
	call_routine(0x2182B1, r, bus);
	r.xde = screens::kScratch;
	set_hi16(r.xwa, 0x0103);
	set_lo16(r.xbc, kPageTiles);
	set_byte1(r.xhl, 2);
	call_routine(0x206425, r, bus);  // text.draw_plain
	screens::put_panel(bus, r, 0, 18, 2, 2, 2, 0x0500 | kPageTiles, kPageRecord);
}

void list_pages(Bus &bus, Regs &r)
{
	bus.charge(60);
	set_lo16(r.xbc, uint16_t(tab(bus, r) * 2));
	r.xix = kTabSizes;
	set_lo16(r.xbc, bus.read16(r.xix + int16_t(lo16(r.xbc))));
	r.xix = kOwned;
	set_lo16(r.xwa, first_card(bus, r));
	set_lo16(r.xix, uint16_t(lo16(r.xix) + lo16(r.xwa)));
	set_byte0(r.xde, 8);
	// 0x252256: count the owned cards, pages - 1 into +0x48
	set_lo16(r.xwa, 0);
	do {
		bus.charge(16);
		if (bus.read8(r.xix++) != 0)
			inc_wa(r);
		set_lo16(r.xbc, uint16_t(lo16(r.xbc) - 1));
	} while (lo16(r.xbc));
	if (lo16(r.xwa) != 0) {
		const uint16_t n = lo16(r.xwa);
		set_byte0(r.xwa, uint8_t(n / 8));  // div WA,E: A = quotient, W = remainder
		set_byte1(r.xwa, uint8_t(n % 8));
		if (byte1(r.xwa) == 0)
			set_byte0(r.xwa, uint8_t(byte0(r.xwa) - 1));
	}
	bus.write8(r.xiz + 0x48, byte0(r.xwa));
	call_routine(kClampPage, r, bus);
}

void album_pages(Bus &bus, Regs &r)
{
	bus.charge(60);
	set_lo16(r.xwa, uint16_t(tab(bus, r) * 2));
	r.xix = kTabSizes;
	const uint16_t n = bus.read16(r.xix + int16_t(lo16(r.xwa)));
	set_byte0(r.xwa, uint8_t(n / 8));
	set_byte1(r.xwa, uint8_t(n % 8));
	if (byte1(r.xwa) == 0)
		set_byte0(r.xwa, uint8_t(byte0(r.xwa) - 1));
	bus.write8(r.xiz + 0x48, byte0(r.xwa));
	call_routine(kClampPage, r, bus);
}

} // namespace cf2::game::card_sort
