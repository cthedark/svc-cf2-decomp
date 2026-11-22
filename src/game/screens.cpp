// SPDX-License-Identifier: MIT
// Card list cells (ROM 0x2522AD-0x252367, 0x2533B3-0x2533DC) and the number
// formatter they use (0x2182B1). Evidence: docs/notes-game.md (2026-11-22).
#include "screens.h"

#include <initializer_list>

namespace cf2::game::screens {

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
