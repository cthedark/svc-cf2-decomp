// SPDX-License-Identifier: MIT
// Register shims for the grid cursor (cursor.h, wave 7).
#include "cursor.h"
#include "routines.h"

namespace cf2::game {

namespace {

// 0x250343: flags untouched (only loads and stores), so nothing is declared unused.
void run_setup(Regs &r, Bus &bus) { cursor::setup(bus, r); }

} // namespace

const std::vector<Routine> &cursor_routines()
{
	static const std::vector<Routine> kCursor = {
		{ 0x250343, "cursor.setup", "cursor", run_setup, {}, "grid cursor: descriptor XIX into the cursor record XIY (layout deck_bar.cursor.*)" },
	};
	return kCursor;
}

} // namespace cf2::game
