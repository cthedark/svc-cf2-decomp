// SPDX-License-Identifier: MIT
// K2GE (Neo Geo Pocket Color graphics chip): registers, VRAM and a scanline renderer.
//
// Written for cvs-cf2-decomp. The register layout and pixel rules follow MAME's
// BSD-3 k1ge.cpp (read for reference, not copied) and public NGPC hardware notes;
// see docs/notes-machine.md for what was confirmed and how.
#pragma once

#include <array>
#include <cstdint>

namespace ngpc {

constexpr int kScreenW = 160;
constexpr int kScreenH = 152;

class K2GE;

// Render hook for asset override packs and a later high-resolution renderer
// (src/gfx/, docs/notes-gfx.md). before_line() runs before each visible line is
// drawn. While `chars` is set, the renderer draws character tiles from it (512
// tiles x 16 bytes, the layout of VRAM 0xA000) instead of from VRAM. The CPU
// still reads and writes VRAM, so the game cannot see the hook. While
// cell_chars[p] is set (p 0 = plane 1, 1 = plane 2), a map cell c (32 * row +
// column) with a non-null cell_chars[p][c] is drawn from those 16 bytes instead
// of its character slot (position-keyed overrides).
struct RenderHook {
	virtual ~RenderHook() = default;
	virtual void before_line(int line, const K2GE &k2ge) = 0;
	const uint8_t *chars = nullptr;
	const uint8_t *const *cell_chars[2] = { nullptr, nullptr };
};

// Line tap for the high-resolution renderer (src/hires/, docs/upscale.md "Render
// model"): on_line() runs for each visible line right after the RenderHook's
// before_line(), before the line is drawn, so it sees the state the native renderer
// uses for that line. Read only; it must not change the K2GE.
struct LineTap {
	virtual ~LineTap() = default;
	virtual void on_line(int line, const K2GE &k2ge) = 0;
};

class K2GE {
public:
	// All offsets are relative to CPU address 0x8000 (0x0000-0x3FFF).
	std::array<uint8_t, 0x4000> vram{};
	RenderHook *render_hook = nullptr;  // not owned; nullptr = draw VRAM as is
	LineTap *line_tap = nullptr;        // not owned; nullptr = no line record

	void reset();

	uint8_t read(uint16_t off) const;
	void write(uint16_t off, uint8_t data);

	// Machine-driven timing state.
	int raster_line = 0;      // RAS.V
	int raster_hpos = 0;      // RAS.H (already divided by 4; the machine sets it on each CPU read)
	void set_vblank(bool on); // status 0x010 bit 6

	bool vblank_irq_enabled() const { return vram[0x000] & 0x80; }
	bool hblank_irq_enabled() const { return vram[0x000] & 0x40; }
	bool k1ge_compat() const { return vram[0x7e2] & 0x80; }

	// Renders one visible line (0-151) into a 160-pixel row of 12-bit colours
	// (0x0BGR, as stored in palette RAM).
	void render_line(int line, uint16_t *out) const;

	// Decoding helpers (public for unit tests).
	// Colour index 0-3 of pixel x (0 = leftmost) of a tile row word.
	static int row_pixel(uint16_t row, int x, bool hflip)
	{
		int px = hflip ? 7 - x : x;
		return (row >> (14 - 2 * px)) & 3;
	}
	uint16_t tile_row(int tile, int row) const
	{
		const int a = (tile & 0x1ff) * 16 + (row & 7) * 2;
		const uint8_t *c = render_hook && render_hook->chars ? render_hook->chars : &vram[0x2000];
		return uint16_t(c[a] | (c[a + 1] << 8));
	}
	uint16_t palette_color(uint16_t off) const
	{
		return uint16_t((vram[off] | (vram[off + 1] << 8)) & 0x0fff);
	}

private:
	void draw_plane(int line, uint16_t map_base, uint8_t sx, uint8_t sy, uint16_t pal_base,
	                int mono_group, uint16_t *out) const;
	void draw_sprites(int line, int priority, uint16_t *out) const;
	uint16_t mono_color(int group, int index) const;
};

// 12-bit 0x0BGR palette word -> 0x00RRGGBB.
inline uint32_t rgb12_to_rgb24(uint16_t c)
{
	uint32_t r = (c & 0xf) * 17, g = ((c >> 4) & 0xf) * 17, b = ((c >> 8) & 0xf) * 17;
	return (r << 16) | (g << 8) | b;
}

} // namespace ngpc
