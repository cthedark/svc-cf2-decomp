// SPDX-License-Identifier: MIT
// The grid cursor (cursor.h): set-up 0x250343-0x250363, the name entry steps
// 0x250636-0x250724 / 0x250748-0x2507F4, the helpers 0x2507F5-0x25084F and
// 0x251064-0x251126. Read from the disassembly (docs/notes-game.md, wave 8).
#include "cursor.h"

#include "layout_cards.h"
#include "names.h"
#include "routines.h"

#include <algorithm>

namespace cf2::game::cursor {

namespace {

constexpr uint32_t kPadPressed = 0x4FDB, kPadHeld = 0x4FDA, kPadRepeat = 0x4FDD;
constexpr uint32_t kSound = 0x207A09;
constexpr uint32_t kPadUpDown = 0x2008A7, kPadLeftRight = 0x2008C5, kPadOption = 0x20090A;
constexpr uint32_t kSpriteShow = 0x202C66;  // the task's sprite (not read further)
constexpr uint32_t kBlinkShown = 0x251044;  // the cursor's blink while it stands still
constexpr uint32_t kTaskSleep = 0x2013FF;
// The name entry page line's items are 6 grid columns apart (descriptor 0x2479A0).
constexpr int kLineStep = 6;

void sound(Bus &bus, Regs &r, uint16_t id)
{
	set_lo16(r.xwa, id);
	call_routine(kSound, r, bus);
}

uint32_t task_at(Bus &bus, const Regs &r, int off) { return bus.read16(r.xiz + uint32_t(off)); }

void next_step(Bus &bus, Regs &r, uint32_t step)
{
	r.xix = step;
	bus.write32(r.xiz, step);
}

} // namespace

Descriptor descriptor(Bus &bus, uint32_t at)
{
	Descriptor d{ bus.read8(at), bus.read8(at + 1), bus.read8(at + 2), bus.read8(at + 3),
		      bus.read8(at + 4), bus.read8(at + 5), bus.read8(at + 6), bus.read8(at + 7) };
	// positions are in pixels: 8 per tile
	auto columns = [&](layout::CardId c0, layout::CardId c1, int base_px) {
		d.x = uint8_t(base_px + 8 * layout::get(c0));
		d.step_x = uint8_t(layout::get(c1) - layout::get(c0));
	};
	switch (at) {
	case kDeckBarDescriptor:
		d.x = uint8_t(layout::get(layout::DECK_BAR_CURSOR_X) * 8);
		d.y = uint8_t(layout::get(layout::DECK_BAR_CURSOR_Y) * 8);
		d.step_x = uint8_t(layout::get(layout::DECK_BAR_CURSOR_STEP));
		break;
	case kGlossaryDescriptor:  // the text area's column 0 is screen column 4, its cursor at 3
		columns(layout::GLOSSARY_COL0, layout::GLOSSARY_COL1, 24);
		break;
	case kCardMenuDescriptor:  // the dialogue box: text column c's cursor at screen column c
		columns(layout::CARD_MENU_COL0, layout::CARD_MENU_COL1, 0);
		break;
	case kBuildChoiceDescriptor:
		columns(layout::BUILD_CHOICE_COL0, layout::BUILD_CHOICE_COL1, 0);
		break;
	case kListCursorDescriptor:
	case kListCursorDescriptor2:
		d.x = uint8_t(8 * layout::get(layout::LIST_CURSOR_X));
		break;
	case kNameGridDescriptor:
		if (const name_entry::Pack *p = names::pack())
			d.cols = uint8_t(p->cols());
		break;
	default:
		break;
	}
	return d;
}

void setup(Bus &bus, Regs &r)
{
	const Descriptor d = descriptor(bus, r.xix);
	bus.write8(r.xiy + 0x52, d.cols);
	bus.write8(r.xiy + 0x53, d.rows);
	bus.write8(r.xiy + 0x56, d.x);
	bus.write8(r.xiy + 0x57, d.y);
	bus.write8(r.xiy + 0x54, d.step_x);
	bus.write8(r.xiy + 0x55, d.step_y);
	bus.write8(r.xiy + 0x58, d.mode);
	bus.write8(r.xiy + 0x0E, d.extra);
	r.xix += 8;
	bus.charge(66);  // cf2-fntest: 66 states per entry
}

void move_axis(Bus &bus, Regs &r, bool horizontal)
{
	set_byte0(r.xde, 0);
	call_routine(horizontal ? kPadLeftRight : kPadUpDown, r, bus);
	bus.charge(25);  // cf2-fntest (name_entry_rom): ROM 54.8 / 67.2 states per entry
	if (!r.carry())
		return;
	if (horizontal) {
		// the held direction must be the one repeating (no diagonal): else no move
		const uint8_t d = uint8_t(bus.read8(kPadHeld) & 0x0F);
		set_byte1(r.xde, d);
		if (d != bus.read8(kPadRepeat)) {
			r.set_carry(false);
			return;
		}
	}
	r.xix = r.xiz + (horizontal ? 0x50 : 0x51);
	const uint8_t count = byte0(r.xwa);
	const bool wrap = byte1(r.xwa) == 0xFF;
	bus.charge(40);
	r.set_carry(true);
	if (count <= 1) {
		set_byte0(r.xde, 0xFF);
		return;
	}
	const uint8_t last = uint8_t(count - 1);
	set_byte0(r.xwa, last);
	const int8_t pos = int8_t(uint8_t(bus.read8(r.xix) + byte0(r.xbc)));
	bus.write8(r.xix, uint8_t(pos));
	if (pos < 0) {  // off the first item
		set_byte0(r.xde, 0xFF);
		bus.write8(r.xix, 0);
		if (!wrap)
			return;
		bus.write8(r.xix, last);
	} else if (pos > int8_t(last)) {  // off the last item
		set_byte0(r.xde, 0xFF);
		bus.write8(r.xix, last);
		if (!wrap)
			return;
		bus.write8(r.xix, 0);
	}
	sound(bus, r, 0x4005);
	bus.write16(r.xiz + 0x5C, 0x0010);
	r.set_carry(true);
}

void move(Bus &bus, Regs &r)
{
	const uint8_t mode = bus.read8(r.xiz + 0x58);
	set_byte1(r.xwa, (mode & 2) ? 0xFF : 0x00);
	set_byte0(r.xwa, bus.read8(r.xiz + 0x53));
	bus.charge(66);  // cf2-fntest: 172 states per entry with the moves
	move_axis(bus, r, false);
	if (r.carry())
		return;
	set_byte1(r.xwa, (mode & 1) ? 0xFF : 0x00);
	set_byte0(r.xwa, bus.read8(r.xiz + 0x52));
	move_axis(bus, r, true);
}

void item(Bus &bus, Regs &r)
{
	const uint16_t product = uint16_t(bus.read8(r.xiz + 0x51) * bus.read8(r.xiz + 0x52));
	set_lo16(r.xwa, product);
	set_byte0(r.xwa, uint8_t(byte0(r.xwa) + bus.read8(r.xiz + 0x50)));
	bus.charge(33);  // cf2-fntest: 33 states per entry
}

namespace {

// A = the column (row), WA = A * step; with_div: A += column / divisor when
// the divisor byte is above 1 (`div HL`: L = quotient, H = remainder).
void scaled(Bus &bus, Regs &r, int pos, int step, int divisor, bool with_div, bool signed_hl)
{
	const uint8_t a = bus.read8(r.xiz + uint32_t(pos));
	set_lo16(r.xwa, uint16_t(a * bus.read8(r.xiz + uint32_t(step))));
	if (with_div) {
		const uint8_t d = bus.read8(r.xiz + uint32_t(divisor));
		bus.charge(11);  // cf2-fntest: 57 states per entry with the divisor <= 1, 46 without the test
		if (d > 1) {
			const uint16_t hl = signed_hl ? uint16_t(int16_t(int8_t(a))) : a;
			set_lo16(r.xhl, uint16_t(uint8_t(hl / d) | uint16_t(uint8_t(hl % d)) << 8));
			set_byte0(r.xwa, uint8_t(byte0(r.xwa) + byte0(r.xhl)));
			bus.charge(45);
		}
	}
	set_lo16(r.xwa, uint16_t(lo16(r.xwa) << 3));
}

} // namespace

void sprite_x(Bus &bus, Regs &r, bool with_div)
{
	scaled(bus, r, 0x50, 0x54, 0x59, with_div, false);
	set_lo16(r.xhl, uint16_t(int16_t(int8_t(bus.read8(r.xiz + 0x56)))));
	set_lo16(r.xwa, uint16_t(lo16(r.xwa) + lo16(r.xhl)));
	bus.write16(r.xiz + 0x12, lo16(r.xwa));
	bus.charge(46);
}

void sprite_y(Bus &bus, Regs &r, bool with_div)
{
	scaled(bus, r, 0x51, 0x55, 0x5A, with_div, true);
	set_lo16(r.xhl, bus.read8(r.xiz + 0x57));
	set_lo16(r.xwa, uint16_t(lo16(r.xwa) + lo16(r.xhl)));
	bus.write16(r.xiz + 0x16, lo16(r.xwa));
	bus.charge(46);
}

void pad_or_move(Bus &bus, Regs &r)
{
	bus.write8(r.xiy, 0);
	bus.charge(78);  // cf2-fntest: 224 states per entry with the moves
	// 0x250812: A (bit 4) or B (bit 5) pressed this tick
	const uint8_t a = uint8_t(bus.read8(kPadPressed) & 0x30);
	set_byte0(r.xwa, a);
	r.set_carry(false);
	if (a) {
		const bool is_a = (a & 0x10) != 0;
		bus.write8(r.xiy, is_a ? 1 : 2);
		sound(bus, r, 0x600A);
		sound(bus, r, is_a ? 0x400A : 0x4006);
		r.set_carry(true);
		return;
	}
	set_byte1(r.xwa, 0x00);
	set_byte0(r.xwa, bus.read8(r.xiz + 0x53));
	move_axis(bus, r, false);
	if (r.carry())
		return;
	set_byte1(r.xwa, 0xFF);
	set_byte0(r.xwa, bus.read8(r.xiz + 0x52));
	move_axis(bus, r, true);
	set_byte0(r.xde, 0);
}

namespace {

// 0x250847: the screen is closing (+0x37 = 0xFF): show the sprite, sleep.
void closing(Bus &bus, Regs &r)
{
	call_routine(kSpriteShow, r, bus);
	call_routine(kTaskSleep, r, bus);
}

// 0x25068F / 0x25076C: the item into the screen's byte `item_at`, the sprite
// to it, the blink.
void show(Bus &bus, Regs &r, int item_at)
{
	item(bus, r);
	r.xiy = task_at(bus, r, 0x0C);
	bus.write8(r.xiy + uint32_t(item_at), byte0(r.xwa));
	sprite_x(bus, r, true);
	sprite_y(bus, r, true);
	call_routine(kSpriteShow, r, bus);
	call_routine(kBlinkShown, r, bus);
	bus.charge(40);
}

// Hands the cursor to the other task (+0x5E) and puts this one to sleep: its
// +0x3A = 0, ours 0xFF, the screen's `report` byte 0, sound, the blink timer,
// and our next step `resume`.
void hand_over(Bus &bus, Regs &r, int report, uint32_t resume)
{
	bus.write8(r.xiy + 0x3A, 0);
	bus.write8(r.xiz + 0x3A, 0xFF);
	r.xiy = task_at(bus, r, 0x0C);
	bus.write8(r.xiy + uint32_t(report), 0);
	sound(bus, r, 0x4005);
	bus.write16(r.xiz + 0x5C, 0x0010);
	next_step(bus, r, resume);
	bus.charge(80);
}

} // namespace

void name_grid_step(Bus &bus, Regs &r)
{
	constexpr uint32_t kFullStep = 0x250674, kResume = 0x250627;
	r.xiy = task_at(bus, r, 0x0C);
	bus.charge(100);  // cf2-fntest (name_entry_rom): ROM 706 states per entry with the calls
	if (bus.read8(r.xiy + 0x37) == 0xFF) {
		closing(bus, r);
		return;
	}
	call_routine(kPadOption, r, bus);
	bool to_end = !(r.f & FLAG_Z);
	if (to_end) {
		sound(bus, r, 0x4005);
	} else {
		r.xiy = task_at(bus, r, 0x0C) + 0x55;
		pad_or_move(bus, r);
		if (bus.read8(r.xiy) == 1) {
			// A: the editor (+0x60) types the cell; when its name is already at
			// its last byte the cursor goes to END on the next tick (0x250674)
			r.xiy = task_at(bus, r, 0x60);
			set_byte0(r.xhl, bus.read8(r.xiy + 0x50));
			set_byte1(r.xhl, uint8_t(bus.read8(r.xiy + 0x52) - 1));
			bus.charge(40);
			if (byte0(r.xhl) >= byte1(r.xhl)) {
				next_step(bus, r, kFullStep);
				show(bus, r, 0x56);
				return;
			}
		}
		if (byte0(r.xde) != 0xFF) {
			show(bus, r, 0x56);
			return;
		}
		// UP/DOWN off the grid: to the page line, row 0 (or its last row going up),
		// the item under the column
		r.xiy = task_at(bus, r, 0x5E);
		bus.write8(r.xiy + 0x51, 0);
		if (byte0(r.xbc) != 1) {
			set_byte0(r.xwa, uint8_t(bus.read8(r.xiy + 0x53) - 1));
			bus.write8(r.xiy + 0x51, byte0(r.xwa));
		}
		const uint8_t col = bus.read8(r.xiz + 0x50);
		set_lo16(r.xwa, uint16_t(uint8_t(col / kLineStep) | uint16_t(uint8_t(col % kLineStep)) << 8));
		// a pack grid wider than 17 columns has columns past the line's last item
		const uint8_t line_items = bus.read8(r.xiy + 0x52);
		if (line_items && byte0(r.xwa) >= line_items)
			set_byte0(r.xwa, uint8_t(line_items - 1));
		bus.write8(r.xiy + 0x50, byte0(r.xwa));
		hand_over(bus, r, 0x55, kResume);
		return;
	}
	// 0x2506F5: OPTION (or a full name): the cursor to END
	r.xiy = task_at(bus, r, 0x5E);
	bus.write8(r.xiy + 0x51, 0);
	bus.write8(r.xiy + 0x50, 2);
	bus.write8(r.xiy + 0x3A, 0);
	bus.write8(r.xiz + 0x3A, 0xFF);
	r.xiy = task_at(bus, r, 0x0C);
	bus.write8(r.xiy + 0x55, 0);
	bus.write8(r.xiz + 0x50, 0);
	bus.write16(r.xiz + 0x5C, 0x0010);
	next_step(bus, r, kResume);
	bus.charge(80);
}

void name_line_step(Bus &bus, Regs &r)
{
	constexpr uint32_t kResume = 0x250739;
	r.xiy = task_at(bus, r, 0x0C);
	bus.charge(100);  // cf2-fntest (name_entry_rom): ROM 588 states per entry with the calls
	if (bus.read8(r.xiy + 0x37) == 0xFF) {
		closing(bus, r);
		return;
	}
	call_routine(kPadOption, r, bus);
	if (!(r.f & FLAG_Z)) {  // 0x2507DD: OPTION: to END
		sound(bus, r, 0x4005);
		bus.write16(r.xiz + 0x5C, 0x0010);
		bus.write8(r.xiz + 0x50, 2);
		next_step(bus, r, kResume);
		return;
	}
	r.xiy = task_at(bus, r, 0x0C) + 0x57;
	pad_or_move(bus, r);
	if (byte0(r.xde) != 0xFF) {
		show(bus, r, 0x58);
		return;
	}
	// UP/DOWN off the line: back to the grid (+0x5E), its row 0 going down or
	// its last row going up, at item * 6 + (the grid's column % 6)
	r.xiy = task_at(bus, r, 0x5E);
	bus.write8(r.xiy + 0x51, 0);
	if (byte0(r.xbc) != 1) {
		set_byte0(r.xwa, uint8_t(bus.read8(r.xiy + 0x53) - 1));
		bus.write8(r.xiy + 0x51, byte0(r.xwa));
	}
	set_lo16(r.xwa, uint16_t(bus.read8(r.xiz + 0x50) * kLineStep));
	const uint8_t c = bus.read8(r.xiy + 0x50);
	set_lo16(r.xbc, uint16_t(uint8_t(c / kLineStep) | uint16_t(uint8_t(c % kLineStep)) << 8));
	set_byte0(r.xwa, uint8_t(byte0(r.xwa) + byte1(r.xbc)));
	const uint8_t cols = bus.read8(r.xiy + 0x52);
	if (byte0(r.xwa) >= cols)
		set_byte0(r.xwa, uint8_t(cols - 1));
	bus.write8(r.xiy + 0x50, byte0(r.xwa));
	hand_over(bus, r, 0x57, kResume);
}

} // namespace cf2::game::cursor
