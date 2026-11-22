// SPDX-License-Identifier: MIT
#include "cards.h"

namespace cf2::game::cards {

namespace {
constexpr uint32_t kNoRecord = 0xFFFFFFFF;
}

// Card numbers are 0-424. (The ROM forms 4 * card in 16 bits; that only
// differs from this for numbers of 0x2000 and up, which no data holds.)
uint32_t record_address(Bus &bus, uint16_t card)
{
	bus.charge(30);
	return bus.read32(kRecordTable + 4u * card);
}

uint32_t record_address_or_first(Bus &bus, uint16_t card)
{
	const uint32_t a = record_address(bus, card);
	bus.charge(20);
	return a != kNoRecord ? a : record_address(bus, 1);
}

uint8_t rarity(Bus &bus, uint16_t card)
{
	bus.charge(12);
	return bus.read8(record_address(bus, card) + RARITY);
}

Record load(Bus &bus, uint16_t card)
{
	const uint32_t a = record_address(bus, card);
	Record r{};
	for (uint32_t i = 0; i < 16; ++i) {
		r.name[i] = bus.read8(a + NAME + i);
		r.ability_name[i] = bus.read8(a + ABILITY_NAME + i);
	}
	r.rarity = bus.read8(a + RARITY);
	r.ability_effect = bus.read8(a + ABILITY_EFFECT);
	r.ability_kind = bus.read8(a + ABILITY_KIND);
	r.ability_text = bus.read16(a + ABILITY_TEXT);
	r.profile_text = bus.read16(a + PROFILE_TEXT);
	r.bp = bus.read8(a + BP);
	r.sp = bus.read8(a + SP);
	for (uint32_t i = 0; i < 3; ++i)
		r.support[i] = bus.read16(a + SUPPORT + 2 * i);
	r.group = bus.read8(a + GROUP);
	return r;
}

} // namespace cf2::game::cards
