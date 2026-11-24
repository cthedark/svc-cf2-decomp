// SPDX-License-Identifier: MIT
// Register shims for the grid cursor (cursor.h, waves 7 and 8).
#include "cursor.h"
#include "routines.h"

namespace cf2::game {

namespace {

constexpr uint8_t kAllFlags = 0xff;
constexpr uint8_t kAllButCarry = uint8_t(kAllFlags & ~FLAG_C);

// 0x250343: flags untouched (only loads and stores), so nothing is declared unused.
void run_setup(Regs &r, Bus &bus) { cursor::setup(bus, r); }
void run_move(Regs &r, Bus &bus) { cursor::move(bus, r); }
void run_move_v(Regs &r, Bus &bus) { cursor::move_axis(bus, r, false); }
void run_move_h(Regs &r, Bus &bus) { cursor::move_axis(bus, r, true); }
void run_item(Regs &r, Bus &bus) { cursor::item(bus, r); }
void run_x(Regs &r, Bus &bus) { cursor::sprite_x(bus, r, false); }
void run_x_div(Regs &r, Bus &bus) { cursor::sprite_x(bus, r, true); }
void run_y(Regs &r, Bus &bus) { cursor::sprite_y(bus, r, false); }
void run_y_div(Regs &r, Bus &bus) { cursor::sprite_y(bus, r, true); }
void run_pad_or_move(Regs &r, Bus &bus) { cursor::pad_or_move(bus, r); }
void run_name_grid(Regs &r, Bus &bus) { cursor::name_grid_step(bus, r); }
void run_name_line(Regs &r, Bus &bus) { cursor::name_line_step(bus, r); }

} // namespace

const std::vector<Routine> &cursor_routines()
{
	static const std::vector<Routine> kCursor = {
		{ 0x250343, "cursor.setup", "cursor", run_setup, {}, "grid cursor: descriptor XIX into the cursor record XIY (layout deck_bar.cursor.*, *.col0/col1, name grid width)" },
		{ 0x25100B, "cursor.move", "cursor", run_move, { .f = kAllButCarry }, "grid cursor: UP/DOWN, else LEFT/RIGHT (wrap by +0x58 bits 1/0) -> carry, E = 0xFF at an edge" },
		{ 0x25108A, "cursor.move_rows", "cursor", run_move_v, { .f = kAllButCarry }, "grid cursor: UP/DOWN over A rows (W = 0xFF wraps) -> carry, E" },
		{ 0x25106E, "cursor.move_cols", "cursor", run_move_h, { .f = kAllButCarry }, "grid cursor: LEFT/RIGHT over A columns (W = 0xFF wraps) -> carry, E" },
		{ 0x251064, "cursor.item", "cursor", run_item, { .f = kAllFlags }, "grid cursor: A = row * cols + column" },
		{ 0x2510CF, "cursor.sprite_x", "cursor", run_x, { .f = kAllFlags }, "grid cursor: sprite x = column * step * 8 + x -> +0x12" },
		{ 0x2510E3, "cursor.sprite_x_div", "cursor", run_x_div, { .f = kAllFlags }, "grid cursor: sprite x, + column / +0x59 items" },
		{ 0x2510FB, "cursor.sprite_y", "cursor", run_y, { .f = kAllFlags }, "grid cursor: sprite y = row * step * 8 + y -> +0x16" },
		{ 0x25110F, "cursor.sprite_y_div", "cursor", run_y_div, { .f = kAllFlags }, "grid cursor: sprite y, + row / +0x5A items" },
		{ 0x2507F5, "cursor.pad_or_move", "cursor", run_pad_or_move, { .f = kAllButCarry }, "grid cursor: A/B into (XIY), else UP/DOWN, LEFT/RIGHT (wrap)" },
		{ 0x250636, "cursor.name_grid", "cursor", run_name_grid, { .f = kAllFlags }, "name entry grid step: A reports, UP/DOWN off the grid to the page line (column / 6), OPTION to END" },
		{ 0x250748, "cursor.name_line", "cursor", run_name_line, { .f = kAllFlags }, "name entry page line step: UP/DOWN back to the grid (item * 6 + column % 6), OPTION to END" },
	};
	return kCursor;
}

} // namespace cf2::game
