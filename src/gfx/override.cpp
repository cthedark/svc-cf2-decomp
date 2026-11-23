// SPDX-License-Identifier: MIT
#include "override.h"

#include <cstring>

namespace cf2::gfx {

TileOverrides::TileOverrides(const Pack &pack) : m_pack(pack)
{
	const auto &items = m_pack.items();
	auto add = [this](uint64_t key, int item, int tile) {
		auto [it, added] = m_key_index.emplace(key, int(m_keys.size()));
		if (added)
			m_keys.emplace_back();
		m_keys[size_t(it->second)].uses.emplace_back(item, tile);
	};
	for (int i = 0; i < int(items.size()); ++i) {
		for (int t = 0; t < int(items[size_t(i)].tiles.size()); ++t)
			add(items[size_t(i)].tiles[size_t(t)].key, i, t);
		for (uint64_t key : items[size_t(i)].require)
			add(key, i, -1);  // counts for min_tiles, replaces nothing
	}
	m_present.assign(items.size(), 0);
	m_active.assign(items.size(), false);
	m_ever.assign(items.size(), false);
	m_slot_key.fill(-1);
	m_slot_src.fill({ -1, -1 });
}

void TileOverrides::install(ngpc::K2GE &k2ge)
{
	m_primed = false;
	chars = nullptr;
	k2ge.render_hook = this;
}

void TileOverrides::uninstall(ngpc::K2GE &k2ge)
{
	if (k2ge.render_hook == this)
		k2ge.render_hook = nullptr;
	chars = nullptr;
}

// Records that slot `slot` now holds `tile` and keeps the per-key and per-item
// counts in step.
void TileOverrides::set_slot(int slot, const uint8_t *tile)
{
	std::memcpy(&m_seen[size_t(slot) * 16], tile, 16);
	auto found = m_key_index.find(tile_key(tile));
	const int now = found == m_key_index.end() ? -1 : found->second;
	const int was = m_slot_key[size_t(slot)];
	if (now == was)
		return;
	if (was >= 0 && --m_keys[size_t(was)].count == 0)
		for (auto [item, t] : m_keys[size_t(was)].uses)
			--m_present[size_t(item)];
	if (now >= 0 && m_keys[size_t(now)].count++ == 0)
		for (auto [item, t] : m_keys[size_t(now)].uses)
			++m_present[size_t(item)];
	m_slot_key[size_t(slot)] = now;
}

void TileOverrides::refresh_slot(int slot)
{
	uint8_t *dst = &m_shadow[size_t(slot) * 16];
	const int k = m_slot_key[size_t(slot)];
	if (k >= 0)
		for (auto [item, t] : m_keys[size_t(k)].uses)
			if (t >= 0 && m_active[size_t(item)]) {
				std::memcpy(dst, m_pack.items()[size_t(item)].tiles[size_t(t)].data.data(), 16);
				m_slot_src[size_t(slot)] = { item, t };
				return;
			}
	std::memcpy(dst, &m_seen[size_t(slot) * 16], 16);
	m_slot_src[size_t(slot)] = { -1, -1 };
}

void TileOverrides::before_line(int, const ngpc::K2GE &k2ge)
{
	const uint8_t *vchars = &k2ge.vram[0x2000];
	if (m_primed && std::memcmp(vchars, m_seen.data(), m_seen.size()) == 0)
		return;
	std::vector<int> changed;
	for (int s = 0; s < 512; ++s)
		if (!m_primed || std::memcmp(vchars + s * 16, &m_seen[size_t(s) * 16], 16) != 0) {
			set_slot(s, vchars + s * 16);
			changed.push_back(s);
		}
	m_primed = true;

	bool flipped = false;
	int active = 0;
	for (size_t i = 0; i < m_active.size(); ++i) {
		const bool on = m_present[i] >= m_pack.items()[i].min_tiles;
		flipped |= on != m_active[i];
		m_active[i] = on;
		if (on) {
			m_ever[i] = true;
			++active;
		}
	}
	m_active_count = active;
	if (flipped)
		for (int s = 0; s < 512; ++s)
			refresh_slot(s);
	else
		for (int s : changed)
			refresh_slot(s);
	// With nothing replaced the renderer reads VRAM itself.
	chars = m_active_count ? m_shadow.data() : nullptr;
}

std::vector<std::string> TileOverrides::active_items() const
{
	std::vector<std::string> out;
	for (size_t i = 0; i < m_active.size(); ++i)
		if (m_active[i])
			out.push_back(m_pack.items()[i].id);
	return out;
}

std::pair<int, int> TileOverrides::slot_source(int slot) const
{
	if (slot < 0 || slot >= 512 || !chars)
		return { -1, -1 };
	return m_slot_src[size_t(slot)];
}

} // namespace cf2::gfx
