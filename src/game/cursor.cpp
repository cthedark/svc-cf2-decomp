// SPDX-License-Identifier: MIT
// The grid cursor's set-up (cursor.h; ROM 0x250343-0x250363).
#include "cursor.h"

#include "layout_cards.h"

namespace cf2::game::cursor {

Descriptor descriptor(Bus &bus, uint32_t at)
{
	Descriptor d{ bus.read8(at), bus.read8(at + 1), bus.read8(at + 2), bus.read8(at + 3),
		      bus.read8(at + 4), bus.read8(at + 5), bus.read8(at + 6), bus.read8(at + 7) };
	if (at == kDeckBarDescriptor) {
		// the cursor's position is in pixels: 8 per tile
		d.x = uint8_t(layout::get(layout::DECK_BAR_CURSOR_X) * 8);
		d.y = uint8_t(layout::get(layout::DECK_BAR_CURSOR_Y) * 8);
		d.step_x = uint8_t(layout::get(layout::DECK_BAR_CURSOR_STEP));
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

} // namespace cf2::game::cursor
