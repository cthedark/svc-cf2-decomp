// SPDX-License-Identifier: MIT
// The generic grid cursor (ROM 0x250343 set-up, wave 7; movement, wave 8).
//
// Several screens move a cursor sprite over a grid of items with the same ROM
// code (tasks 0x25047E, 0x250544, 0x2505A0, 0x250613, 0x250725, 0x250E7E,
// 0x250EED and their helpers 0x2507F5 / 0x25100B-0x25112A). The screen gives it
// an 8-byte descriptor, copied into the cursor task's record XIY:
//   +0  cols, rows        -> +0x52, +0x53   the grid's size
//   +2  x, y (pixels)     -> +0x56, +0x57   item 0's cursor position
//   +4  step x, step y    -> +0x54, +0x55   tiles from one item to the next
//   +6  byte              -> +0x58          bit 0: LEFT/RIGHT wrap, bit 1: UP/DOWN wrap,
//                                           bit 4: B is looked at (other bits: not read here)
//   +7  byte              -> +0x0E
// The cursor's place is +0x50 (column) and +0x51 (row); its item is
// row * cols + column (0x251064); its sprite position (+0x12, +0x16) is
// column * step x * 8 + x and row * step y * 8 + y (0x2510CF / 0x2510FB; the
// variants 0x2510E3 / 0x25110F add column / +0x59 (row / +0x5A) items when
// that byte is above 1).
// Descriptors seen (method: dumping the bytes at the callers' lda XIX):
//   0x249CFF deck building button bar 3 x 1 from (16, 8), step 6
//   0x247FA8 glossary 2 x 7 from (24, 32), step 7, 2
//   0x24903B CARD MENU (text 41) 2 x 2 from (8, 120), step 10, 2
//   0x24904B deck build choice (text 44) 2 x 2 from (16, 120), step 10, 2
//   0x247996 name entry grid 17 x 4 from (8, 40), step 1, 2
//   0x2479A0 name entry page line 3 x 1 from (8, 96), step 6
// Evidence: docs/notes-game.md (wave 7 and wave 8, layouts worker).
#pragma once

#include "bus.h"
#include "regs.h"

#include <cstdint>

namespace cf2::game::cursor {

constexpr uint32_t kDeckBarDescriptor = 0x249CFF;
constexpr uint32_t kGlossaryDescriptor = 0x247FA8;
constexpr uint32_t kCardMenuDescriptor = 0x24903B;    // text 41
constexpr uint32_t kBuildChoiceDescriptor = 0x24904B; // text 44
// The card lists' cursor arrow: 0x249B8F (set up by the list screens' shared set-up
// 0x24993E: deck building, album, gift, shop, trade machine; the rows are set
// after) and 0x24B325 (0x24B2A5, for 0x24E857-0x24ED15): both 1 x 8 from (8, 24), step 1, 2.
constexpr uint32_t kListCursorDescriptor = 0x249B8F, kListCursorDescriptor2 = 0x24B325;
constexpr uint32_t kNameGridDescriptor = 0x247996;
constexpr uint32_t kNameLineDescriptor = 0x2479A0;

// The descriptor the cursor gets from `descriptor`: the ROM's bytes, or the
// layout's columns (deck_bar.cursor.*, glossary.col*, card_menu.col*,
// build_choice.col*) and the language pack's name entry grid size.
struct Descriptor {
	uint8_t cols, rows, x, y, step_x, step_y, mode, extra;
};
Descriptor descriptor(Bus &bus, uint32_t descriptor);

// 0x250343: XIX = descriptor, XIY = the cursor task's record. Copies the
// descriptor into the record (above); XIX is left past it (+8), every other
// register as it was.
void setup(Bus &bus, Regs &r);

// The movement helpers. XIZ = the cursor task's record throughout. Each
// leaves the registers as the ROM routine does (flags: only carry).
//
// 0x25100B: UP/DOWN over the rows (wrap when +0x58 bit 1), or else LEFT/RIGHT
// over the columns (wrap when bit 0). Carry = a direction was taken.
void move(Bus &bus, Regs &r);
// 0x25108A (vertical) / 0x25106E (horizontal, only while the direction pad's
// held bits equal its repeat bits): A = the axis' item count, W = 0xFF to
// wrap. Moves +0x51 / +0x50 by the pad's C (+-1), clamped to 0..A-1 (or
// wrapped); E = 0xFF when the cursor stood at an edge (or A <= 1). Sound
// 0x4005 and +0x5C = 0x10 when it moved. Carry = the pad was pressed.
void move_axis(Bus &bus, Regs &r, bool horizontal);
// 0x251064: A = +0x51 * +0x52 + +0x50 (W = the product's high byte).
void item(Bus &bus, Regs &r);
// 0x2510CF / 0x2510E3 (with_div) / 0x2510FB / 0x25110F (with_div): the
// sprite's x into +0x12 or y into +0x16.
void sprite_x(Bus &bus, Regs &r, bool with_div);
void sprite_y(Bus &bus, Regs &r, bool with_div);
// 0x2507F5: XIY = a byte to report A / B in ((XIY) = 1 A, 2 B, sounds, carry);
// else UP/DOWN (no wrap) and LEFT/RIGHT (wrap), E = 0 after the horizontal.
void pad_or_move(Bus &bus, Regs &r);
// 0x250636: the name entry grid's step (task 0x250613). A on a cell reports
// to the screen (+0x55 = 1; a full name sends the cursor to END), UP/DOWN off
// the grid hands the cursor to the page line task (+0x5E) at the column
// below (column / 6, at most the line's last item), OPTION goes to END.
void name_grid_step(Bus &bus, Regs &r);
// 0x250748: the name entry page line's step (task 0x250725): UP/DOWN hands
// the cursor back to the grid task (+0x5E) at item * 6 + (column % 6), at
// most the grid's last column.
void name_line_step(Bus &bus, Regs &r);

} // namespace cf2::game::cursor
