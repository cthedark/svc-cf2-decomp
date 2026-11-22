// SPDX-License-Identifier: MIT
#include "rom_data.h"

#include <algorithm>

namespace cf2bot {

namespace {
constexpr uint32_t kTextTable = 0x2E0000;
constexpr int kTextIds = 6250;
constexpr uint32_t kCardTable = 0x280000;
constexpr int kCards = 425;
} // namespace

void TextIndex::load(const Memory &mem)
{
	m_sorted.clear();
	m_ptr.assign(kTextIds, 0xFFFFFFFF);
	for (int id = 0; id < kTextIds; ++id) {
		const uint32_t p = mem.u32(kTextTable + 4 * uint32_t(id));
		m_ptr[size_t(id)] = p;
		if (p != 0xFFFFFFFF)
			m_sorted.push_back({ p, id });
	}
	std::sort(m_sorted.begin(), m_sorted.end(), [](const Entry &a, const Entry &b) { return a.ptr < b.ptr; });
}

int TextIndex::id_at(uint32_t ptr) const
{
	if (m_sorted.empty() || ptr <= m_sorted.front().ptr)
		return -1;
	// Last string starting strictly before ptr.
	auto it = std::lower_bound(m_sorted.begin(), m_sorted.end(), ptr,
	                           [](const Entry &e, uint32_t p) { return e.ptr < p; });
	--it;
	// Strings in the main bank are short; a pointer far past the last start is
	// outside the text (for example a pointer into RAM).
	if (ptr - it->ptr > 0x400)
		return -1;
	return it->id;
}

uint32_t TextIndex::start_of(int id) const
{
	return (id >= 0 && size_t(id) < m_ptr.size()) ? m_ptr[size_t(id)] : 0xFFFFFFFF;
}

CardKind card_kind(int n)
{
	if (n >= 1 && n <= 320)
		return CardKind::Character;
	if (n >= 321 && n <= 384)
		return CardKind::Action;
	if (n >= 385 && n <= 424)
		return CardKind::Reaction;
	return CardKind::None;
}

void CardTable::load(const Memory &mem)
{
	m_cards.assign(kCards, CardInfo{});
	for (int n = 0; n < kCards; ++n) {
		const uint32_t r = mem.u32(kCardTable + 4 * uint32_t(n));
		CardInfo &c = m_cards[size_t(n)];
		c.number = n;
		c.kind = card_kind(n);
		c.rarity = mem.u8(r + 0x20);
		c.ability_effect = mem.u8(r + 0x22);
		c.ability_kind = mem.u8(r + 0x23);
		c.ability_text = mem.u16(r + 0x24);
		c.bp = mem.u8(r + 0x28) * 100;
		c.sp = mem.u8(r + 0x29);
		for (int k = 0; k < 3; ++k)
			c.support[k] = mem.u16(r + 0x2A + 2 * uint32_t(k));
	}
}

const CardInfo &CardTable::operator[](int n) const
{
	if (n < 0 || size_t(n) >= m_cards.size())
		return m_none;
	return m_cards[size_t(n)];
}

} // namespace cf2bot
