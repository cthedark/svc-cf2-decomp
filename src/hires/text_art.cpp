// SPDX-License-Identifier: MIT
#include "text_art.h"

#include "text_records.h"

namespace cf2::hires::text {

const cf2::hires::HiTile *TextArt::get(int slot, const uint8_t *bytes, int n)
{
	Hit h;
	if (n < 2 || !records().find(uint16_t(slot), bytes, h))
		return nullptr;
	std::string key(reinterpret_cast<const char *>(bytes), 16);
	key.push_back(char(slot & 0xFF));
	key.push_back(char(slot >> 8));
	key.push_back(char(n));
	const uint64_t serial = h.run->serial;
	key.append(reinterpret_cast<const char *>(&serial), sizeof serial);
	if (auto it = m_tiles.find(key); it != m_tiles.end()) {
		++m_served;
		return &it->second;
	}
	if (m_none.count(key))
		return nullptr;
	cf2::hires::HiTile t;
	t.size = 8 * n;
	t.idx.resize(size_t(t.size * t.size));
	if (!m_src.tile(uint16_t(slot), bytes, n, t.idx.data())) {
		m_none.emplace(std::move(key), true);
		return nullptr;
	}
	++m_served;
	return &m_tiles.emplace(std::move(key), std::move(t)).first->second;
}

bool TextArt::trim(size_t limit)
{
	if (m_tiles.size() + m_none.size() <= limit)
		return false;
	m_tiles.clear();
	m_none.clear();
	return true;
}

} // namespace cf2::hires::text
