// SPDX-License-Identifier: MIT
#include "k2ge.h"

#include <algorithm>

namespace ngpc {

void K2GE::reset()
{
	vram.fill(0);
	raster_line = 0;
	raster_hpos = 0;
	// Power-on register values (MAME k1ge.cpp device_reset, BSD-3, read for reference).
	vram[0x004] = 0xff;  // WSI.H
	vram[0x005] = 0xff;  // WSI.V
	vram[0x007] = 0xc6;  // REF
	for (int i = 0x101; i <= 0x117; ++i)
		if (i & 3)
			vram[i] = 0x07;
	vram[0x118] = 0x07;
	vram[0x400] = 0xff;  // LED control
	vram[0x402] = 0x80;  // LED flash rate
	vram[0x7e0] = 0x52;
}

uint8_t K2GE::read(uint16_t off) const
{
	off &= 0x3fff;
	switch (off) {
	case 0x008: return uint8_t(raster_hpos);
	case 0x009: return uint8_t(raster_line);
	default: return vram[off];
	}
}

void K2GE::write(uint16_t off, uint8_t data)
{
	off &= 0x3fff;
	switch (off) {
	case 0x008: case 0x009: case 0x010:
		return;  // read-only (raster position, status)
	case 0x030:
		data &= 0x80;
		break;
	case 0x7e2:
		// MODE can only be changed while 0x7F0 holds the unlock value 0xAA.
		if (vram[0x7f0] != 0xaa)
			return;
		data &= 0x80;
		break;
	default:
		if (off >= 0x100 && off <= 0x117)
			data &= 0x07;
		// Only the low 4 bits of a palette entry's high byte exist (12-bit colour).
		if (off >= 0x200 && off < 0x400 && (off & 1))
			data &= 0x0f;
		break;
	}
	vram[off] = data;
}

void K2GE::set_vblank(bool on)
{
	if (on)
		vram[0x010] |= 0x40;
	else
		vram[0x010] &= uint8_t(~0xc0);
}

uint16_t K2GE::mono_color(int group, int index) const
{
	// K1GE-compatible mode: each of the six mono palettes (sprite 0/1, plane1 0/1,
	// plane2 0/1) maps its 3-bit shade through an 8-entry colour table at 0x380.
	int shade = vram[0x100 + group * 4 + index] & 7;
	return palette_color(uint16_t(0x380 + group * 16 + shade * 2));
}

void K2GE::draw_plane(int line, uint16_t map_base, uint8_t sx, uint8_t sy, uint16_t pal_base,
                      int mono_group, uint16_t *out) const
{
	const bool compat = k1ge_compat();
	const int py = (line + sy) & 0xff;
	const uint16_t row_base = uint16_t(map_base + (py >> 3) * 64);
	const uint8_t *const *cells = render_hook ? render_hook->cell_chars[map_base == 0x1000 ? 0 : 1] : nullptr;
	for (int x = 0; x < kScreenW; ++x) {
		const int px = (x + sx) & 0xff;
		const uint16_t ea = uint16_t(row_base + (px >> 3) * 2);
		const uint16_t entry = uint16_t(vram[ea] | (vram[ea + 1] << 8));
		const bool hflip = entry & 0x8000;
		const bool vflip = entry & 0x4000;
		const int row = vflip ? 7 - (py & 7) : (py & 7);
		const uint8_t *own = cells ? cells[(py >> 3) * 32 + (px >> 3)] : nullptr;
		const uint16_t bits = own ? uint16_t(own[row * 2] | own[row * 2 + 1] << 8) : tile_row(entry & 0x1ff, row);
		const int c = row_pixel(bits, px & 7, hflip);
		if (!c)
			continue;
		if (compat)
			out[x] = mono_color(mono_group + ((entry >> 13) & 1), c);
		else
			out[x] = palette_color(uint16_t(pal_base + ((entry >> 9) & 0xf) * 8 + c * 2));
	}
}

void K2GE::draw_sprites(int line, int priority, uint16_t *out) const
{
	struct Spr { uint16_t data; uint8_t x, y; int index; };
	Spr list[64];
	int n = 0;
	uint8_t chain_x = 0, chain_y = 0;
	const bool compat = k1ge_compat();

	for (int i = 0; i < 64; ++i) {
		const uint16_t a = uint16_t(0x800 + i * 4);
		const uint16_t data = uint16_t(vram[a] | (vram[a + 1] << 8));
		const uint8_t ox = vram[a + 2], oy = vram[a + 3];
		// Bit 10: X relative to the previous sprite; bit 9: Y relative to it.
		chain_x = uint8_t((data & 0x0400) ? chain_x + ox : vram[0x020] + ox);
		chain_y = uint8_t((data & 0x0200) ? chain_y + oy : vram[0x021] + oy);
		if (((data >> 11) & 3) != priority)
			continue;
		if (uint8_t(line - chain_y) >= 8)
			continue;
		list[n++] = Spr{ data, chain_x, chain_y, i };
	}
	// Lower-numbered sprites are drawn last, so they appear on top.
	for (int k = n - 1; k >= 0; --k) {
		const Spr &s = list[k];
		int row = uint8_t(line - s.y);
		if (s.data & 0x4000)
			row = 7 - row;
		const uint16_t bits = tile_row(s.data & 0x1ff, row);
		const bool hflip = s.data & 0x8000;
		for (int j = 0; j < 8; ++j) {
			const int px = (s.x + j) & 0xff;
			if (px >= kScreenW)
				continue;
			const int c = row_pixel(bits, j, hflip);
			if (!c)
				continue;
			if (compat)
				out[px] = mono_color((s.data >> 13) & 1, c);
			else
				out[px] = palette_color(uint16_t(0x200 + (vram[0xc00 + s.index] & 0xf) * 8 + c * 2));
		}
	}
}

void K2GE::render_line(int line, uint16_t *out) const
{
	if (render_hook)
		render_hook->before_line(line, *this);
	if (line_tap)
		line_tap->on_line(line, *this);
	const int wx = vram[0x002], wy = vram[0x003], ww = vram[0x004], wh = vram[0x005];
	const uint16_t window = palette_color(uint16_t(0x3f0 + (vram[0x012] & 7) * 2));

	if (line < wy || line >= wy + wh) {
		std::fill(out, out + kScreenW, window);
	} else {
		const int bg_index = ((vram[0x118] & 0xc0) == 0x80) ? (vram[0x118] & 7) : 0;
		std::fill(out, out + kScreenW, palette_color(uint16_t(0x3e0 + bg_index * 2)));

		const bool swap = vram[0x030] & 0x80;  // 1: plane 2 in front of plane 1
		draw_sprites(line, 1, out);
		if (swap)
			draw_plane(line, 0x1000, vram[0x032], vram[0x033], 0x280, 2, out);
		else
			draw_plane(line, 0x1800, vram[0x034], vram[0x035], 0x300, 4, out);
		draw_sprites(line, 2, out);
		if (swap)
			draw_plane(line, 0x1800, vram[0x034], vram[0x035], 0x300, 4, out);
		else
			draw_plane(line, 0x1000, vram[0x032], vram[0x033], 0x280, 2, out);
		draw_sprites(line, 3, out);

		for (int x = 0; x < std::min(wx, kScreenW); ++x)
			out[x] = window;
		for (int x = std::max(0, wx + ww); x < kScreenW; ++x)
			out[x] = window;
	}

	if (vram[0x012] & 0x80)  // NEG: invert the whole display
		for (int x = 0; x < kScreenW; ++x)
			out[x] = uint16_t(~out[x] & 0x0fff);
}

} // namespace ngpc
