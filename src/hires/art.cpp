// SPDX-License-Identifier: MIT
#include "art.h"

#include <cctype>
#include <fstream>
#include <iterator>
#include <set>

namespace cf2::hires {

HiTile resample(const HiTile &t, int size)
{
	HiTile o;
	o.size = size;
	o.idx.resize(size_t(size) * size_t(size));
	if (t.has_detail()) {
		o.detail.resize(o.idx.size());
		o.detail_pal = t.detail_pal;
	}
	for (int y = 0; y < size; ++y) {
		const int sy = y * t.size / size;
		for (int x = 0; x < size; ++x) {
			const int sx = x * t.size / size;
			o.idx[size_t(y * size + x)] = t.idx[size_t(sy * t.size + sx)];
			if (t.has_detail())
				o.detail[size_t(y * size + x)] = t.detail[size_t(sy * t.size + sx)];
		}
	}
	return o;
}

bool parse_netpbm(const std::vector<uint8_t> &b, Image &out, std::string *err)
{
	size_t p = 0;
	auto skip = [&] {
		for (;;) {
			while (p < b.size() && std::isspace(b[p]))
				++p;
			if (p < b.size() && b[p] == '#')
				while (p < b.size() && b[p] != '\n')
					++p;
			else
				return;
		}
	};
	auto number = [&](int *v) {
		skip();
		if (p >= b.size() || !std::isdigit(b[p]))
			return false;
		long n = 0;
		while (p < b.size() && std::isdigit(b[p]) && n < 100000)
			n = n * 10 + (b[p++] - '0');
		*v = int(n);
		return true;
	};
	if (b.size() < 2 || b[0] != 'P' || (b[1] != '5' && b[1] != '6')) {
		*err = "not a binary PGM (P5) or PPM (P6) file";
		return false;
	}
	out.channels = b[1] == '5' ? 1 : 3;
	p = 2;
	int maxval = 0;
	if (!number(&out.w) || !number(&out.h) || !number(&maxval) || out.w <= 0 || out.h <= 0 || maxval <= 0 ||
	    maxval > 255) {
		*err = "bad netpbm header (width, height, maxval 1-255)";
		return false;
	}
	if (p >= b.size() || !std::isspace(b[p])) {
		*err = "bad netpbm header";
		return false;
	}
	++p;
	const size_t n = size_t(out.w) * size_t(out.h) * size_t(out.channels);
	if (b.size() - p < n) {
		*err = "netpbm file is truncated";
		return false;
	}
	out.px.assign(b.begin() + long(p), b.begin() + long(p + n));
	return true;
}

bool load_netpbm(const std::string &path, Image &out, std::string *err)
{
	std::ifstream f(path, std::ios::binary);
	if (!f) {
		*err = "cannot open " + path;
		return false;
	}
	std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	if (!parse_netpbm(bytes, out, err)) {
		*err = path + ": " + *err;
		return false;
	}
	return true;
}

bool load_image(const std::string &path, Image &out, std::string *err)
{
	std::ifstream f(path, std::ios::binary);
	if (!f) {
		*err = "cannot open " + path;
		return false;
	}
	std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	if (!(is_png(bytes) ? parse_png(bytes, out, err) : parse_netpbm(bytes, out, err))) {
		*err = path + ": " + *err;
		return false;
	}
	return true;
}

bool PackArt::load(const cf2::gfx::Pack &pack, std::string *err)
{
	m_tiles.clear();
	m_items.clear();
	m_by_key.clear();
	m_by_cell.clear();
	m_key_items.clear();
	m_has_cells = false;
	for (const cf2::gfx::PackItem &it : pack.items()) {
		if (it.hires_scale < 2 || it.hires_image.empty())
			continue;
		const int item = int(m_items.size());
		ItemInfo info{ it.id, it.min_tiles, {} };
		std::set<uint64_t> keys;
		for (const auto &t : it.tiles)
			keys.insert(t.key);
		for (const auto &t : it.art_tiles)
			keys.insert(t.key);
		for (uint64_t k : it.require)
			keys.insert(k);
		info.keys.assign(keys.begin(), keys.end());
		for (uint64_t k : info.keys)
			m_key_items[k].push_back(item);
		m_items.push_back(info);

		Image img, det;
		if (!load_image(it.hires_image, img, err)) {
			*err = it.id + ": " + *err;
			return false;
		}
		const int S = it.hires_scale, ts = 8 * S;
		if (img.channels != 1 || img.w % ts || img.h % ts) {
			*err = it.id + ": the hires image must be a greyscale PGM or PNG whose sides are multiples of " + std::to_string(ts);
			return false;
		}
		for (uint8_t v : img.px)
			if (v > 3) {
				*err = it.id + ": hires image values must be colour indices 0-3";
				return false;
			}
		const bool has_det = !it.hires_detail.empty();
		if (has_det) {
			if (!load_image(it.hires_detail, det, err)) {
				*err = it.id + ": " + *err;
				return false;
			}
			if (det.channels != 3 || det.w != img.w || det.h != img.h) {
				*err = it.id + ": the detail image must be an RGB PPM or PNG of the image's size";
				return false;
			}
		}
		auto add = [&](const cf2::gfx::PackTile &pt) -> bool {
			if ((pt.at_col + 1) * ts > img.w || (pt.at_row + 1) * ts > img.h) {
				*err = it.id + ": a tile's \"at\" is outside the hires image";
				return false;
			}
			ArtTile a;
			a.item = item;
			a.solo = pt.solo;
			a.cells = pt.cells;
			a.native.size = ts;
			a.native.idx.resize(size_t(ts) * size_t(ts));
			const bool pal = pt.has_palette || it.hires_has_palette;
			if (has_det && pal) {
				a.native.detail.resize(a.native.idx.size());
				a.native.detail_pal = pt.has_palette ? pt.palette : it.hires_palette;
			}
			for (int y = 0; y < ts; ++y)
				for (int x = 0; x < ts; ++x) {
					const size_t s = size_t(pt.at_row * ts + y) * size_t(img.w) + size_t(pt.at_col * ts + x);
					a.native.idx[size_t(y * ts + x)] = img.px[s];
					if (a.native.has_detail())
						a.native.detail[size_t(y * ts + x)] =
							uint32_t(det.px[s * 3]) << 16 | uint32_t(det.px[s * 3 + 1]) << 8 | det.px[s * 3 + 2];
				}
			const int index = int(m_tiles.size());
			if (a.cells.empty())
				m_by_key[pt.key].push_back(index);
			else {
				m_has_cells = true;
				for (uint16_t pc : a.cells)
					m_by_cell[pt.key].emplace_back(pc, index);
			}
			m_tiles.push_back(std::move(a));
			return true;
		};
		for (const auto &t : it.tiles)
			if (!add(t))
				return false;
		for (const auto &t : it.art_tiles)
			if (!add(t))
				return false;
	}
	m_active.assign(m_items.size(), 0);
	m_slot.fill(-1);
	m_cell.fill(-1);
	m_slot_key.fill(0);
	return true;
}

void PackArt::update(const uint8_t *raw, const uint8_t *map)
{
	if (m_tiles.empty())
		return;
	++m_version;
	std::vector<int> present(m_items.size(), 0);
	std::set<uint64_t> seen;
	for (int s = 0; s < 512; ++s) {
		const uint64_t k = cf2::gfx::tile_key(raw + s * 16);
		m_slot_key[size_t(s)] = k;
		if (!seen.insert(k).second)
			continue;
		if (auto it = m_key_items.find(k); it != m_key_items.end())
			for (int item : it->second)
				++present[size_t(item)];
	}
	for (size_t i = 0; i < m_items.size(); ++i)
		m_active[i] = present[i] >= m_items[i].min_tiles;
	for (int s = 0; s < 512; ++s) {
		m_slot[size_t(s)] = -1;
		if (auto it = m_by_key.find(m_slot_key[size_t(s)]); it != m_by_key.end())
			for (int t : it->second)
				if (m_tiles[size_t(t)].solo || m_active[size_t(m_tiles[size_t(t)].item)]) {
					m_slot[size_t(s)] = t;
					break;
				}
	}
	m_cell.fill(-1);
	if (!m_has_cells)
		return;
	for (int pc = 0; pc < 2048; ++pc) {
		const int slot = (map[pc * 2] | map[pc * 2 + 1] << 8) & 0x1ff;
		auto it = m_by_cell.find(m_slot_key[size_t(slot)]);
		if (it == m_by_cell.end())
			continue;
		for (auto [cell, t] : it->second)
			if (cell == pc && (m_tiles[size_t(t)].solo || m_active[size_t(m_tiles[size_t(t)].item)])) {
				m_cell[size_t(pc)] = t;
				break;
			}
	}
}

const HiTile *PackArt::get(int t, int n)
{
	ArtTile &a = m_tiles[size_t(t)];
	if (a.native.size == 8 * n)
		return &a.native;
	auto &slot = a.at[size_t(n)];
	if (!slot)
		slot = std::make_unique<HiTile>(resample(a.native, 8 * n));
	return slot.get();
}

const HiTile *PackArt::slot_art(int slot, int n)
{
	const int t = m_slot[size_t(slot & 511)];
	return t < 0 ? nullptr : get(t, n);
}

const HiTile *PackArt::cell_art(int pc, int slot, int n)
{
	if (m_has_cells) {
		const int t = m_cell[size_t(pc)];
		if (t >= 0)
			return get(t, n);
	}
	return slot_art(slot, n);
}

std::vector<std::string> PackArt::active_items() const
{
	std::vector<std::string> out;
	for (size_t i = 0; i < m_items.size(); ++i)
		if (m_active[i])
			out.push_back(m_items[i].id);
	return out;
}

} // namespace cf2::hires
