// SPDX-License-Identifier: MIT
// The generic grid cursor's set-up (ROM 0x250343, wave 7).
//
// Several screens move a cursor sprite over a grid of items with the same ROM
// code (task 0x250E7E and its helpers 0x250636-0x2507F5 / 0x251064-0x25110F).
// The screen gives it an 8-byte descriptor, copied into the cursor task's
// record XIY:
//   +0  cols, rows        -> +0x52, +0x53   the grid's size
//   +2  x, y (pixels)     -> +0x56, +0x57   item 0's cursor position
//   +4  step x, step y    -> +0x54, +0x55   tiles from one item to the next
//   +6  byte              -> +0x58          (sprite / mode byte: not looked at)
//   +7  byte              -> +0x0E          (not looked at)
// Descriptors seen: 0x249CFF deck building button bar (3 x 1 from (16, 8), step
// 6), 0x247FA8 glossary (2 x 7 from (24, 32), step 7, 2), 0x247996 name entry
// grid (17 x 4 from (8, 40), step 1, 2), 0x2479A0 its page line (3 x 1 from
// (8, 96), step 6). Method: disassembly of 0x250343 and of the callers
// 0x249370, 0x247E29 (docs/notes-game.md, wave 7).
#pragma once

#include "bus.h"
#include "regs.h"

#include <cstdint>

namespace cf2::game::cursor {

constexpr uint32_t kDeckBarDescriptor = 0x249CFF;

// The descriptor the cursor gets from `descriptor`: the ROM's bytes, or for the
// deck building button bar the layout's position and step (deck_bar.cursor.*).
struct Descriptor {
	uint8_t cols, rows, x, y, step_x, step_y, mode, extra;
};
Descriptor descriptor(Bus &bus, uint32_t descriptor);

// 0x250343: XIX = descriptor, XIY = the cursor task's record. Copies the
// descriptor into the record (above); XIX is left past it (+8), every other
// register as it was.
void setup(Bus &bus, Regs &r);

} // namespace cf2::game::cursor
