// SPDX-License-Identifier: MIT
#include "render.h"

#include <algorithm>
#include <cstring>

namespace cf2::hires {

namespace {

struct Rgb {
	uint32_t v[4096];
	Rgb()
	{
		for (int c = 0; c < 4096; ++c)
			v[c] = ngpc::rgb12_to_rgb24(uint16_t(c));
	}
};
const Rgb &rgb()
{
	static const Rgb t;
	return t;
}

// Pixel (x, y) of a 2bpp tile as shown with the given flips.
inline int pix(const uint8_t *t, int x, int y, bool hf, bool vf)
{
	const int row = vf ? 7 - y : y;
	const uint16_t bits = uint16_t(t[row * 2] | t[row * 2 + 1] << 8);
	return ngpc::K2GE::row_pixel(bits, x, hf);
}

inline int ring_value(int v, int code, int centre_code)
{
	return v == 0 ? 0 : code == centre_code ? v : v + 4;
}

uint64_t fnv(const uint8_t *p, size_t n, uint64_t h = 0xcbf29ce484222325ull)
{
	for (size_t i = 0; i < n; ++i) {
		h ^= p[i];
		h *= 0x100000001b3ull;
	}
	return h;
}

} // namespace

void scale_nearest(const uint32_t *native, int n, uint32_t *out, int stride)
{
	for (int y = 0; y < ngpc::kScreenH; ++y) {
		uint32_t *row = out + size_t(y * n) * size_t(stride);
		const uint32_t *src = native + y * ngpc::kScreenW;
		for (int x = 0; x < ngpc::kScreenW; ++x)
			for (int i = 0; i < n; ++i)
				row[x * n + i] = src[x];
		for (int r = 1; r < n; ++r)
			std::memcpy(row + size_t(r) * size_t(stride), row, size_t(ngpc::kScreenW * n) * 4);
	}
}

Renderer::Renderer()
{
	(void)rgb();
}

void Renderer::set_scale(int n)
{
	n = std::clamp(n, 1, 8);
	if (n != m_n) {
		m_n = n;
		m_filtered.clear();
		invalidate();
	}
}

void Renderer::set_filter(Filter f)
{
	if (f != m_filter) {
		m_filter = f;
		m_filtered.clear();
		invalidate();
	}
}

void Renderer::build_luts(const LineState &s)
{
	const auto &c24 = rgb().v;
	m_compat = s.compat();
	for (int layer = 0; layer < 3; ++layer)
		for (int code = 0; code < 16; ++code)
			for (int c = 0; c < 4; ++c) {
				uint16_t w;
				if (m_compat) {
					const int group = layer == 2 ? 0 : layer == 0 ? 2 : 4;
					w = s.mono_color(group + (code & 1), c);
				} else {
					const int base = layer == 2 ? 0x200 : layer == 0 ? 0x280 : 0x300;
					w = s.color(base + code * 8 + c * 2);
				}
				m_lut12[layer][code][c] = w;
				m_lut[layer][code][c] = c24[w];
			}
}

void Renderer::build_sprites(int y, const LineState &s)
{
	m_count = 0;
	uint8_t cx = 0, cy = 0;
	for (int i = 0; i < 64; ++i) {
		const uint16_t data = uint16_t(s.spr[i * 4] | s.spr[i * 4 + 1] << 8);
		const uint8_t ox = s.spr[i * 4 + 2], oy = s.spr[i * 4 + 3];
		cx = uint8_t((data & 0x0400) ? cx + ox : s.regs[0x20] + ox);
		cy = uint8_t((data & 0x0200) ? cy + oy : s.regs[0x21] + oy);
		m_sx[size_t(i)] = cx;
		m_sy[size_t(i)] = cy;
		if (((data >> 11) & 3) == 0 || uint8_t(y - cy) >= 8)
			continue;
		m_list[m_count++] = Spr{ cx, cy, data, i };
	}
}

const HiTile *Renderer::filtered(const uint8_t *grid)
{
	uint8_t tag[2] = { uint8_t(m_filter), uint8_t(m_n) };
	const uint64_t key = fnv(tag, 2, fnv(grid, size_t(kGrid * kGrid)));
	auto it = m_filtered.find(key);
	if (it != m_filtered.end())
		return &it->second;
	HiTile &t = m_filtered[key];
	filter_tile(m_filter, grid, m_n, t);
	return &t;
}

const Renderer::Res &Renderer::cell(int pc)
{
	Res &res = m_cell_res[size_t(pc)];
	if (m_cell_gen[size_t(pc)] == m_gen)
		return res;
	m_cell_gen[size_t(pc)] = m_gen;
	const int p = pc >> 10, c = pc & 1023;
	const uint16_t entry = uint16_t(m_v.map[size_t(pc) * 2] | m_v.map[size_t(pc) * 2 + 1] << 8);
	const int slot = entry & 0x1ff;
	const uint8_t *drawn = m_v.has_cell[size_t(pc)] ? m_v.cell[size_t(pc)].data() : &m_v.drawn[size_t(slot) * 16];
	if (!m_providers.empty()) {
		const CellQuery q{ p, c, entry, slot, drawn, cf2::gfx::tile_key(&m_v.raw[size_t(slot) * 16]), m_line };
		for (ArtProvider *pr : m_providers)
			if (const HiTile *t = pr->cell_art(q, m_n); t && t->size == 8 * m_n) {
				++m_stats.provider;
				return res = Res{ t, true, 2 };
			}
	}
	if (m_art)
		if (const HiTile *t = m_art->cell_art(pc, slot, m_n)) {
			++m_stats.pack;
			return res = Res{ t, true, 1 };
		}
	// Filter: the cell as shown, with a ring from its neighbours (nearest needs none).
	uint8_t grid[kGrid * kGrid] = {};
	const bool hf = entry & 0x8000, vf = entry & 0x4000;
	for (int y = 0; y < 8; ++y)
		for (int x = 0; x < 8; ++x)
			grid[(y + kRing) * kGrid + x + kRing] = uint8_t(pix(drawn, x, y, hf, vf));
	if (m_filter != Filter::Nearest) {
		const int code = palcode_entry(entry), col = c & 31, row = c >> 5;
		for (int gy = -kRing; gy < 8 + kRing; ++gy)
			for (int gx = -kRing; gx < 8 + kRing; ++gx) {
				const int dx = gx < 0 ? -1 : gx >= 8 ? 1 : 0, dy = gy < 0 ? -1 : gy >= 8 ? 1 : 0;
				if (!dx && !dy)
					continue;
				const int npc = p << 10 | ((row + dy) & 31) << 5 | ((col + dx) & 31);
				const uint16_t ne = uint16_t(m_v.map[size_t(npc) * 2] | m_v.map[size_t(npc) * 2 + 1] << 8);
				const uint8_t *nt = m_v.has_cell[size_t(npc)] ? m_v.cell[size_t(npc)].data()
				                                              : &m_v.drawn[size_t(ne & 0x1ff) * 16];
				const int v = pix(nt, gx & 7, gy & 7, ne & 0x8000, ne & 0x4000);
				grid[(gy + kRing) * kGrid + gx + kRing] = uint8_t(ring_value(v, palcode_entry(ne), code));
			}
	}
	++m_stats.filtered;
	return res = Res{ filtered(grid), false, 0 };
}

const Renderer::Res &Renderer::sprite(int i, const LineState &s)
{
	Res &res = m_spr_res[size_t(i)];
	if (m_spr_res_gen[size_t(i)] == m_spr_gen)
		return res;
	m_spr_res_gen[size_t(i)] = m_spr_gen;
	const uint16_t data = uint16_t(s.spr[i * 4] | s.spr[i * 4 + 1] << 8);
	const int slot = data & 0x1ff;
	const int code = m_compat ? (data >> 13) & 1 : s.sprpal[i] & 15;
	const uint8_t *drawn = &m_v.drawn[size_t(slot) * 16];
	if (!m_providers.empty()) {
		const SpriteQuery q{ i, data, code, slot, drawn, cf2::gfx::tile_key(&m_v.raw[size_t(slot) * 16]), m_line };
		for (ArtProvider *pr : m_providers)
			if (const HiTile *t = pr->sprite_art(q, m_n); t && t->size == 8 * m_n) {
				++m_stats.provider;
				return res = Res{ t, true, 2 };
			}
	}
	if (m_art)
		if (const HiTile *t = m_art->slot_art(slot, m_n)) {
			++m_stats.pack;
			return res = Res{ t, true, 1 };
		}
	uint8_t grid[kGrid * kGrid] = {};
	const bool hf = data & 0x8000, vf = data & 0x4000;
	for (int y = 0; y < 8; ++y)
		for (int x = 0; x < 8; ++x)
			grid[(y + kRing) * kGrid + x + kRing] = uint8_t(pix(drawn, x, y, hf, vf));
	if (m_filter != Filter::Nearest) {
		// Ring from sprites exactly one tile away with the same priority.
		const int prio = (data >> 11) & 3;
		for (int j = 0; j < 64; ++j) {
			if (j == i)
				continue;
			const uint16_t dj = uint16_t(s.spr[j * 4] | s.spr[j * 4 + 1] << 8);
			if (((dj >> 11) & 3) != prio)
				continue;
			const int dx = int8_t(uint8_t(m_sx[size_t(j)] - m_sx[size_t(i)]));
			const int dy = int8_t(uint8_t(m_sy[size_t(j)] - m_sy[size_t(i)]));
			if ((dx != -8 && dx != 0 && dx != 8) || (dy != -8 && dy != 0 && dy != 8) || (!dx && !dy))
				continue;
			const uint8_t *nt = &m_v.drawn[size_t(dj & 0x1ff) * 16];
			const int ncode = m_compat ? (dj >> 13) & 1 : s.sprpal[j] & 15;
			for (int gy = -kRing; gy < 8 + kRing; ++gy)
				for (int gx = -kRing; gx < 8 + kRing; ++gx) {
					const int tx = gx - dx, ty = gy - dy;
					if (tx < 0 || tx >= 8 || ty < 0 || ty >= 8 || (gx >= 0 && gx < 8 && gy >= 0 && gy < 8))
						continue;
					uint8_t &g = grid[(gy + kRing) * kGrid + gx + kRing];
					if (g)
						continue;  // a lower-numbered sprite there is on top
					g = uint8_t(ring_value(pix(nt, tx, ty, dj & 0x8000, dj & 0x4000), ncode, code));
				}
		}
	}
	++m_stats.filtered;
	return res = Res{ filtered(grid), false, 0 };
}

void Renderer::draw_plane_row(int p, int y, int r, const LineState &s, uint32_t *row, uint8_t tag, uint8_t *tags,
                              uint32_t *cols)
{
	const int n = m_n, ts = 8 * n, W = ngpc::kScreenW * n, wrap = 256 * n;
	const int sx = s.regs[0x32 + 2 * p], sy = s.regs[0x33 + 2 * p];
	const int py = (y + sy) & 0xff;
	const int in_row = (py & 7) * n + r;
	const int cell_row = (py >> 3) * 32;
	int X = 0, PX = sx * n;
	while (X < W) {
		const int tc = PX % ts;
		const int run = std::min(ts - tc, W - X);
		const int pc = p << 10 | cell_row | (PX / ts);
		const Res &res = cell(pc);
		const uint16_t entry = uint16_t(m_v.map[size_t(pc) * 2] | m_v.map[size_t(pc) * 2 + 1] << 8);
		const HiTile *t = res.tile;
		const bool hf = res.flip && (entry & 0x8000), vf = res.flip && (entry & 0x4000);
		const int R = vf ? ts - 1 - in_row : in_row;
		const uint8_t *src = &t->idx[size_t(R * ts)];
		const int code = palcode_entry(entry);
		const uint32_t *pal = m_lut[p][code];
		const uint32_t *det = nullptr;
		if (t->has_detail()) {
			const uint16_t *l12 = m_lut12[p][code];
			if (l12[1] == t->detail_pal[0] && l12[2] == t->detail_pal[1] && l12[3] == t->detail_pal[2])
				det = &t->detail[size_t(R * ts)];
		}
		uint32_t *o = row + X;
		if (tags) {  // edge pass: the native pixels (the tile as the K2GE draws it)
			const uint8_t *drawn = m_v.has_cell[size_t(pc)] ? m_v.cell[size_t(pc)].data()
			                                                : &m_v.drawn[size_t(entry & 0x1ff) * 16];
			for (int k = 0; k < run; k += n)
				if (const int v = pix(drawn, (tc + k) / n, py & 7, entry & 0x8000, entry & 0x4000)) {
					tags[(X + k) / n] = tag;
					cols[(X + k) / n] = pal[v];
				}
		}
		if (det) {
			++m_stats.detail;
			for (int k = 0; k < run; ++k) {
				const int sc = hf ? ts - 1 - (tc + k) : tc + k;
				if (src[sc])
					o[k] = det[sc];
			}
		} else if (!hf) {
			const uint8_t *sp = src + tc;
			for (int k = 0; k < run; ++k)
				if (const int v = sp[k])
					o[k] = pal[v];
		} else {
			const uint8_t *sp = src + (ts - 1 - tc);
			for (int k = 0; k < run; ++k)
				if (const int v = sp[-k])
					o[k] = pal[v];
		}
		X += run;
		PX += run;
		if (PX >= wrap)
			PX -= wrap;
	}
}

void Renderer::draw_sprite_row(int prio, int y, int r, uint32_t *row, uint8_t *tags, uint32_t *cols)
{
	const int n = m_n, ts = 8 * n;
	for (int k = m_count - 1; k >= 0; --k) {
		const Spr &sp = m_list[k];
		if (((sp.data >> 11) & 3) != prio)
			continue;
		const Res &res = m_spr_res[size_t(sp.index)];
		const HiTile *t = res.tile;
		const bool hf = res.flip && (sp.data & 0x8000), vf = res.flip && (sp.data & 0x4000);
		const int in_row = uint8_t(y - sp.y) * n + r;
		const int R = vf ? ts - 1 - in_row : in_row;
		const uint8_t *src = &t->idx[size_t(R * ts)];
		const int code = m_compat ? (sp.data >> 13) & 1 : m_sprcode[size_t(sp.index)];
		const uint32_t *pal = m_lut[2][code];
		const uint32_t *det = nullptr;
		if (t->has_detail()) {
			const uint16_t *l12 = m_lut12[2][code];
			if (l12[1] == t->detail_pal[0] && l12[2] == t->detail_pal[1] && l12[3] == t->detail_pal[2])
				det = &t->detail[size_t(R * ts)];
		}
		for (int j = 0; j < 8; ++j) {
			const int px = (sp.x + j) & 0xff;
			if (px >= ngpc::kScreenW)
				continue;
			uint32_t *o = row + px * n;
			for (int i = 0; i < n; ++i) {
				const int J = j * n + i;
				const int sc = hf ? ts - 1 - J : J;
				if (const int v = src[sc])
					o[i] = det ? det[sc] : pal[v];
			}
			if (tags)
				if (const int v = pix(&m_v.drawn[size_t(sp.data & 0x1ff) * 16], j, uint8_t(y - sp.y), sp.data & 0x8000,
				                      sp.data & 0x4000)) {
					tags[px] = uint8_t(2 + prio);
					cols[px] = pal[v];
				}
		}
	}
}

void Renderer::render(const FrameRecord &rec, uint32_t *out, int stride)
{
	const int n = m_n, W = ngpc::kScreenW * n;
	m_v = rec.start();
	if (m_filtered.size() > 40000)
		m_filtered.clear();
	invalidate();
	++m_stats.frames;
	if (m_art && !m_art->empty() &&
	    (!m_art_primed || m_art->version() != m_art_version ||
	     std::memcmp(m_art_raw.data(), m_v.raw.data(), 0x2000) != 0 ||
	     std::memcmp(m_art_map.data(), m_v.map.data(), 0x1000) != 0)) {
		m_art->update(m_v.raw.data(), m_v.map.data());
		m_art_version = m_art->version();
		m_art_raw = m_v.raw;
		m_art_map = m_v.map;
		m_art_primed = true;
	}
	const auto &log = rec.changes();
	size_t ci = 0;
	const LineState *prev = nullptr;
	const auto &c24 = rgb().v;
	for (int y = 0; y < ngpc::kScreenH; ++y) {
		m_line = y;
		if (ci < log.size() && log[size_t(ci)].line <= y) {
			bool art = false;
			while (ci < log.size() && log[ci].line <= y) {
				apply(m_v, log[ci]);
				art |= log[ci].kind == Change::RawChar || log[ci].kind == Change::MapEntry;
				++ci;
			}
			invalidate();
			if (art && m_art && !m_art->empty()) {
				m_art->update(m_v.raw.data(), m_v.map.data());
				m_art_version = m_art->version();
				m_art_raw = m_v.raw;
				m_art_map = m_v.map;
			}
		}
		const LineState &s = rec.line(y);
		if (!prev || std::memcmp(s.pal, prev->pal, sizeof s.pal) != 0 ||
		    std::memcmp(s.mono, prev->mono, sizeof s.mono) != 0 || s.mode != prev->mode)
			build_luts(s);
		if (prev && (std::memcmp(s.spr, prev->spr, sizeof s.spr) != 0 ||
		             std::memcmp(s.sprpal, prev->sprpal, sizeof s.sprpal) != 0 || s.regs[0x20] != prev->regs[0x20] ||
		             s.regs[0x21] != prev->regs[0x21] || s.mode != prev->mode))
			++m_spr_gen;
		prev = &s;
		build_sprites(y, s);
		for (int k = 0; k < m_count; ++k) {
			const int i = m_list[k].index;
			sprite(i, s);
			m_sprcode[size_t(i)] = uint8_t(s.sprpal[i] & 15);
		}

		const int wx = s.regs[0x02], wy = s.regs[0x03], ww = s.regs[0x04], wh = s.regs[0x05];
		const uint32_t window = c24[s.color(0x3f0 + (s.regs[0x12] & 7) * 2)];
		const int bg_index = ((s.mono[0x18] & 0xc0) == 0x80) ? (s.mono[0x18] & 7) : 0;
		const uint32_t back = c24[s.color(0x3e0 + bg_index * 2)];
		const bool swap = s.regs[0x30] & 0x80;
		const bool neg = s.regs[0x12] & 0x80;
		const bool edge = m_edges && m_filter != Filter::Nearest && n >= 2;
		uint8_t *tags = &m_tag[size_t(y * ngpc::kScreenW)];
		uint32_t *cols = &m_ncol[size_t(y * ngpc::kScreenW)];
		for (int r = 0; r < n; ++r) {
			uint32_t *row = out + size_t(y * n + r) * size_t(stride);
			const bool t = edge && r == n / 2;
			uint8_t *tg = t ? tags : nullptr;
			uint32_t *cl = t ? cols : nullptr;
			if (y < wy || y >= wy + wh) {
				std::fill(row, row + W, window);
				if (t) {
					std::fill(tags, tags + ngpc::kScreenW, uint8_t(0));
					std::fill(cols, cols + ngpc::kScreenW, window);
				}
			} else {
				std::fill(row, row + W, back);
				if (t) {
					std::fill(tags, tags + ngpc::kScreenW, uint8_t(0));
					std::fill(cols, cols + ngpc::kScreenW, back);
				}
				draw_sprite_row(1, y, r, row, tg, cl);
				draw_plane_row(swap ? 0 : 1, y, r, s, row, 1, tg, cl);
				draw_sprite_row(2, y, r, row, tg, cl);
				draw_plane_row(swap ? 1 : 0, y, r, s, row, 2, tg, cl);
				draw_sprite_row(3, y, r, row, tg, cl);
				std::fill(row, row + std::min(wx, ngpc::kScreenW) * n, window);
				if (wx + ww < ngpc::kScreenW)
					std::fill(row + std::max(0, wx + ww) * n, row + W, window);
				if (t) {
					const int l = std::min(wx, ngpc::kScreenW), rr = std::max(0, wx + ww);
					for (int x = 0; x < ngpc::kScreenW; ++x)
						if (x < l || x >= rr) {
							tags[x] = 0;
							cols[x] = window;
						}
				}
			}
			if (neg) {
				for (int x = 0; x < W; ++x)
					row[x] ^= 0xffffff;
				if (t)
					for (int x = 0; x < ngpc::kScreenW; ++x)
						cols[x] ^= 0xffffff;
			}
		}
	}
	if (m_edges && m_filter != Filter::Nearest && n >= 2)
		edge_pass(out, stride);
}

void Renderer::edge_pass(uint32_t *out, int stride)
{
	// EPX (Scale2x) corner rules on the composed native frame, at scale N: native
	// pixel E with neighbours B (up), D (left), F (right), H (down); when B != H and
	// D != F, a corner whose two neighbours share a colour (D == B: top left, ...)
	// takes that colour over the pixels of E's N x N block whose far corner is inside
	// the triangle cut by x + y = N / 2 (Scale2x's one pixel at N = 2, Scale3x's
	// corner at 3, 3 pixels at 4, 10 at 8). Applied
	// only where E or one of the two neighbours is of another layer than the rest:
	// edges inside one layer are the per-tile filter's (and its pack art's) job.
	const int n = m_n, W = ngpc::kScreenW, H = ngpc::kScreenH;
	auto col = [&](int x, int y) { return m_ncol[size_t(std::clamp(y, 0, H - 1) * W + std::clamp(x, 0, W - 1))]; };
	auto tag = [&](int x, int y) { return m_tag[size_t(std::clamp(y, 0, H - 1) * W + std::clamp(x, 0, W - 1))]; };
	for (int y = 0; y < H; ++y)
		for (int x = 0; x < W; ++x) {
			const uint32_t E = col(x, y), B = col(x, y - 1), D = col(x - 1, y), F = col(x + 1, y), Hc = col(x, y + 1);
			if (B == Hc || D == F)
				continue;
			const uint8_t te = tag(x, y), tb = tag(x, y - 1), td = tag(x - 1, y), tf = tag(x + 1, y),
			              th = tag(x, y + 1);
			// corner: neighbour colours a, b equal and != E, layers mixed
			const struct { uint32_t c; bool on; int sx, sy; } corner[4] = {
				{ D, D == B && D != E && (td != te || tb != te), 0, 0 },
				{ F, B == F && F != E && (tb != te || tf != te), 1, 0 },
				{ D, D == Hc && D != E && (td != te || th != te), 0, 1 },
				{ F, Hc == F && F != E && (th != te || tf != te), 1, 1 },
			};
			for (const auto &c : corner) {
				if (!c.on)
					continue;
				++m_stats.edge_corners;
				// pixels whose far corner lies inside the triangle: 2 (i + j + 1) <= N
				for (int j = 0; 2 * (j + 1) <= n; ++j)
					for (int i = 0; 2 * (i + j + 1) <= n; ++i) {
						const int ox = c.sx ? n - 1 - i : i, oy = c.sy ? n - 1 - j : j;
						out[size_t(y * n + oy) * size_t(stride) + size_t(x * n + ox)] = c.c;
					}
			}
		}
}

} // namespace cf2::hires
