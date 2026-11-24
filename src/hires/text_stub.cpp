// SPDX-License-Identifier: MIT
#include "text_stub.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <string>

namespace cf2::hires::text {

void StubRenderer::before_line(int line, const ngpc::K2GE &k)
{
	if (capture && line >= 0 && line < ngpc::kScreenH)
		m_lines[size_t(line)] = k.vram;
}

std::vector<uint32_t> nearest(const uint32_t *frame, int n)
{
	const int w = ngpc::kScreenW * n;
	std::vector<uint32_t> out(size_t(w * ngpc::kScreenH * n));
	for (int y = 0; y < ngpc::kScreenH * n; ++y)
		for (int x = 0; x < w; ++x)
			out[size_t(y * w + x)] = frame[(y / n) * ngpc::kScreenW + x / n];
	return out;
}

namespace {

struct Line {
	const uint8_t *v;  // this line's VRAM
	uint16_t pal(uint16_t off) const { return uint16_t((v[off] | v[off + 1] << 8) & 0x0FFF); }
	uint16_t mono(int group, int index) const { return pal(uint16_t(0x380 + group * 16 + (v[0x100 + group * 4 + index] & 7) * 2)); }
	bool compat() const { return v[0x7E2] & 0x80; }
};

class Composer {
public:
	Composer(int n, const TileSource *src, StubRenderer::Stats *st) : m_n(n), m_size(8 * n), m_src(src), m_stats(st) {}

	// The indexed hi-res tile for `tile` as `L` holds it.
	const uint8_t *tile(const Line &L, uint16_t tile)
	{
		tile &= 0x1FF;
		const uint8_t *bytes = L.v + 0x2000 + 16 * tile;
		std::string key(reinterpret_cast<const char *>(bytes), 16);
		key.push_back(char(tile & 0xFF));
		key.push_back(char(tile >> 8));
		auto it = m_cache.find(key);
		if (it != m_cache.end())
			return it->second.data();
		std::vector<uint8_t> t(size_t(m_size * m_size));
		if (m_src && m_src->tile(tile, bytes, m_n, t.data())) {
			if (m_stats)
				++m_stats->text_tiles;
		} else {
			for (int y = 0; y < m_size; ++y) {
				const int r = y / m_n;
				const uint16_t bits = uint16_t(bytes[2 * r] | bytes[2 * r + 1] << 8);
				for (int x = 0; x < m_size; ++x)
					t[size_t(y * m_size + x)] = uint8_t(ngpc::K2GE::row_pixel(bits, x / m_n, false));
			}
			if (m_stats)
				++m_stats->other_tiles;
		}
		return m_cache.emplace(std::move(key), std::move(t)).first->second.data();
	}

	// Index of hi-res pixel (tx, ty) of a tile drawn with these flips.
	int at(const uint8_t *t, int tx, int ty, bool hflip, bool vflip) const
	{
		if (hflip)
			tx = m_size - 1 - tx;
		if (vflip)
			ty = m_size - 1 - ty;
		return t[ty * m_size + tx];
	}

	void plane(const Line &L, int line, int sub, uint16_t map, uint8_t sx, uint8_t sy, uint16_t pal_base, int group,
	           uint16_t *out)
	{
		const int py = (line + sy) & 0xFF;
		const uint16_t row_base = uint16_t(map + (py >> 3) * 64);
		for (int x = 0; x < ngpc::kScreenW; ++x) {
			const int px = (x + sx) & 0xFF;
			const uint16_t ea = uint16_t(row_base + (px >> 3) * 2);
			const uint16_t entry = uint16_t(L.v[ea] | L.v[ea + 1] << 8);
			const uint8_t *t = tile(L, uint16_t(entry & 0x1FF));
			for (int i = 0; i < m_n; ++i) {
				const int c = at(t, (px & 7) * m_n + i, (py & 7) * m_n + sub, entry & 0x8000, entry & 0x4000);
				if (!c)
					continue;
				out[x * m_n + i] = L.compat() ? L.mono(group + ((entry >> 13) & 1), c)
				                              : L.pal(uint16_t(pal_base + ((entry >> 9) & 0xF) * 8 + c * 2));
			}
		}
	}

	void sprites(const Line &L, int line, int sub, int priority, uint16_t *out)
	{
		struct Spr { uint16_t data; uint8_t x, y; int index; };
		Spr list[64];
		int count = 0;
		uint8_t cx = 0, cy = 0;
		for (int i = 0; i < 64; ++i) {
			const uint16_t a = uint16_t(0x800 + i * 4);
			const uint16_t data = uint16_t(L.v[a] | L.v[a + 1] << 8);
			const uint8_t ox = L.v[a + 2], oy = L.v[a + 3];
			cx = uint8_t((data & 0x0400) ? cx + ox : L.v[0x020] + ox);
			cy = uint8_t((data & 0x0200) ? cy + oy : L.v[0x021] + oy);
			if (((data >> 11) & 3) != priority || uint8_t(line - cy) >= 8)
				continue;
			list[count++] = Spr{ data, cx, cy, i };
		}
		for (int k = count - 1; k >= 0; --k) {
			const Spr &s = list[k];
			const uint8_t *t = tile(L, uint16_t(s.data & 0x1FF));
			const int row = uint8_t(line - s.y);
			for (int j = 0; j < 8; ++j) {
				const int px = (s.x + j) & 0xFF;
				if (px >= ngpc::kScreenW)
					continue;
				for (int i = 0; i < m_n; ++i) {
					const int c = at(t, j * m_n + i, row * m_n + sub, s.data & 0x8000, s.data & 0x4000);
					if (!c)
						continue;
					out[px * m_n + i] = L.compat() ? L.mono((s.data >> 13) & 1, c)
					                               : L.pal(uint16_t(0x200 + (L.v[0xC00 + s.index] & 0xF) * 8 + c * 2));
				}
			}
		}
	}

	void row(const Line &L, int line, int sub, uint16_t *out)
	{
		const int w = ngpc::kScreenW * m_n;
		const int wx = L.v[0x002], wy = L.v[0x003], ww = L.v[0x004], wh = L.v[0x005];
		const uint16_t window = L.pal(uint16_t(0x3F0 + (L.v[0x012] & 7) * 2));
		if (line < wy || line >= wy + wh) {
			std::fill(out, out + w, window);
		} else {
			const int bg = ((L.v[0x118] & 0xC0) == 0x80) ? (L.v[0x118] & 7) : 0;
			std::fill(out, out + w, L.pal(uint16_t(0x3E0 + bg * 2)));
			const bool swap = L.v[0x030] & 0x80;
			sprites(L, line, sub, 1, out);
			if (swap)
				plane(L, line, sub, 0x1000, L.v[0x032], L.v[0x033], 0x280, 2, out);
			else
				plane(L, line, sub, 0x1800, L.v[0x034], L.v[0x035], 0x300, 4, out);
			sprites(L, line, sub, 2, out);
			if (swap)
				plane(L, line, sub, 0x1800, L.v[0x034], L.v[0x035], 0x300, 4, out);
			else
				plane(L, line, sub, 0x1000, L.v[0x032], L.v[0x033], 0x280, 2, out);
			sprites(L, line, sub, 3, out);
			for (int x = 0; x < std::min(wx, int(ngpc::kScreenW)) * m_n; ++x)
				out[x] = window;
			for (int x = std::max(0, wx + ww) * m_n; x < w; ++x)
				out[x] = window;
		}
		if (L.v[0x012] & 0x80)
			for (int x = 0; x < w; ++x)
				out[x] = uint16_t(~out[x] & 0x0FFF);
	}

private:
	int m_n, m_size;
	const TileSource *m_src;
	StubRenderer::Stats *m_stats;
	std::map<std::string, std::vector<uint8_t>> m_cache;
};

} // namespace

void StubRenderer::compose(int n, const TileSource *src, std::vector<uint32_t> &out, Stats *stats) const
{
	const int w = ngpc::kScreenW * n;
	out.assign(size_t(w * ngpc::kScreenH * n), 0);
	Composer c(n, src, stats);
	std::vector<uint16_t> row(static_cast<size_t>(w));
	for (int line = 0; line < ngpc::kScreenH; ++line) {
		const Line L{ m_lines[size_t(line)].data() };
		for (int sub = 0; sub < n; ++sub) {
			c.row(L, line, sub, row.data());
			uint32_t *dst = &out[size_t((line * n + sub) * w)];
			for (int x = 0; x < w; ++x)
				dst[x] = ngpc::rgb12_to_rgb24(row[size_t(x)]);
		}
	}
}

} // namespace cf2::hires::text
