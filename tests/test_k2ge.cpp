// SPDX-License-Identifier: MIT
// K2GE tile and sprite decoding.
#include "test.h"

#include "ngpc/k2ge.h"

using ngpc::K2GE;

namespace {
void set_color(K2GE &v, uint16_t off, uint16_t rgb12)
{
	v.write(off, uint8_t(rgb12));
	v.write(uint16_t(off + 1), uint8_t(rgb12 >> 8));
}

void set_tile_row(K2GE &v, int tile, int row, uint16_t bits)
{
	const uint16_t a = uint16_t(0x2000 + tile * 16 + row * 2);
	v.write(a, uint8_t(bits));
	v.write(uint16_t(a + 1), uint8_t(bits >> 8));
}

void set_map(K2GE &v, uint16_t base, int tx, int ty, uint16_t entry)
{
	const uint16_t a = uint16_t(base + ty * 64 + tx * 2);
	v.write(a, uint8_t(entry));
	v.write(uint16_t(a + 1), uint8_t(entry >> 8));
}

void set_sprite(K2GE &v, int i, uint16_t data, uint8_t x, uint8_t y, uint8_t pal)
{
	const uint16_t a = uint16_t(0x800 + i * 4);
	v.write(a, uint8_t(data));
	v.write(uint16_t(a + 1), uint8_t(data >> 8));
	v.write(uint16_t(a + 2), x);
	v.write(uint16_t(a + 3), y);
	v.write(uint16_t(0xc00 + i), pal);
}

// A machine in colour mode with a full window and BG colour 0x123.
K2GE make()
{
	K2GE v;
	v.reset();
	v.write(0x118, 0x80);
	set_color(v, 0x3e0, 0x123);
	set_color(v, 0x3f0, 0x0aa);  // outside-window colour
	return v;
}
} // namespace

TEST_SUITE(k2ge)
{
	// 2-bpp row decoding: leftmost pixel in bits 15-14.
	const uint16_t row = 0xe41b;  // 3 2 1 0 0 1 2 3
	const int expect[8] = { 3, 2, 1, 0, 0, 1, 2, 3 };
	for (int x = 0; x < 8; ++x) {
		CHECK_EQ(K2GE::row_pixel(row, x, false), expect[x]);
		CHECK_EQ(K2GE::row_pixel(row, x, true), expect[7 - x]);
	}
	CHECK_EQ(K2GE::row_pixel(0xc000, 0, false), 3);
	CHECK_EQ(K2GE::row_pixel(0xc000, 7, true), 3);

	// Palette high byte keeps only 4 bits.
	{
		K2GE v = make();
		v.write(0x281, 0xff);
		CHECK_EQ(v.vram[0x281], 0x0f);
	}

	// Scroll plane 1, palette 2, tile 5, with H/V flip and scrolling.
	{
		K2GE v = make();
		set_color(v, 0x280 + 2 * 8 + 1 * 2, 0x00f);
		set_color(v, 0x280 + 2 * 8 + 2 * 2, 0x0f0);
		set_color(v, 0x280 + 2 * 8 + 3 * 2, 0xf00);
		set_tile_row(v, 5, 0, 0xc000);  // row 0: pixel 0 = colour 3
		set_tile_row(v, 5, 7, 0x0001);  // row 7: pixel 7 = colour 1
		set_map(v, 0x1000, 0, 0, uint16_t(5 | (2 << 9)));
		uint16_t line[160];
		v.render_line(0, line);
		CHECK_EQ(line[0], 0xf00);
		CHECK_EQ(line[1], 0x123);  // transparent -> background
		v.render_line(7, line);
		CHECK_EQ(line[7], 0x00f);

		set_map(v, 0x1000, 0, 0, uint16_t(5 | (2 << 9) | 0x8000));  // H flip
		v.render_line(0, line);
		CHECK_EQ(line[0], 0x123);
		CHECK_EQ(line[7], 0xf00);

		set_map(v, 0x1000, 0, 0, uint16_t(5 | (2 << 9) | 0x4000));  // V flip
		v.render_line(0, line);
		CHECK_EQ(line[7], 0x00f);  // row 7 shown on line 0
		v.render_line(7, line);
		CHECK_EQ(line[0], 0xf00);

		set_map(v, 0x1000, 0, 0, uint16_t(5 | (2 << 9)));
		v.write(0x032, 252);  // scroll X: screen x 4 shows plane x 0
		v.render_line(0, line);
		CHECK_EQ(line[4], 0xf00);
		CHECK_EQ(line[0], 0x123);
	}

	// Sprites: palette code, position, H flip, chaining, priority.
	{
		K2GE v = make();
		set_color(v, 0x200 + 1 * 8 + 3 * 2, 0xabc);
		set_tile_row(v, 9, 0, 0xc000);
		set_sprite(v, 0, uint16_t(9 | (3 << 11)), 10, 20, 1);
		uint16_t line[160];
		v.render_line(20, line);
		CHECK_EQ(line[10], 0xabc);
		CHECK_EQ(line[11], 0x123);
		v.render_line(19, line);
		CHECK_EQ(line[10], 0x123);

		set_sprite(v, 0, uint16_t(9 | (3 << 11) | 0x8000), 10, 20, 1);  // H flip
		v.render_line(20, line);
		CHECK_EQ(line[17], 0xabc);
		CHECK_EQ(line[10], 0x123);

		// sprite 1 chained in X to sprite 0 (+8) and in Y (+0)
		set_sprite(v, 0, uint16_t(9 | (3 << 11)), 10, 20, 1);
		set_sprite(v, 1, uint16_t(9 | (3 << 11) | 0x0400 | 0x0200), 8, 0, 1);
		v.render_line(20, line);
		CHECK_EQ(line[18], 0xabc);

		// priority 0 hides a sprite
		set_sprite(v, 1, 0, 0, 0, 0);
		set_sprite(v, 0, uint16_t(9), 10, 20, 1);
		v.render_line(20, line);
		CHECK_EQ(line[10], 0x123);

		// priority 1 sits behind an opaque plane pixel, priority 3 in front
		set_color(v, 0x280 + 0 * 8 + 3 * 2, 0x777);
		set_tile_row(v, 1, 4, 0xffff);
		set_map(v, 0x1000, 1, 2, 1);  // tile at plane (8..15, 16..23) -> screen line 20, x 8-15
		set_sprite(v, 0, uint16_t(9 | (1 << 11)), 10, 20, 1);
		v.render_line(20, line);
		CHECK_EQ(line[10], 0x777);
		set_sprite(v, 0, uint16_t(9 | (3 << 11)), 10, 20, 1);
		v.render_line(20, line);
		CHECK_EQ(line[10], 0xabc);
	}

	// Window: columns left of WBA.H and lines above WBA.V show the window colour.
	{
		K2GE v = make();
		v.write(0x002, 8);
		v.write(0x003, 4);
		v.write(0x004, 100);
		v.write(0x005, 100);
		uint16_t line[160];
		v.render_line(10, line);
		CHECK_EQ(line[7], 0x0aa);
		CHECK_EQ(line[8], 0x123);
		CHECK_EQ(line[108], 0x0aa);
		v.render_line(3, line);
		CHECK_EQ(line[50], 0x0aa);
	}

	// MODE (0x7E2) only changes after the 0xAA unlock in 0x7F0.
	{
		K2GE v = make();
		v.write(0x7e2, 0x80);
		CHECK_EQ(v.vram[0x7e2], 0x00);
		v.write(0x7f0, 0xaa);
		v.write(0x7e2, 0x80);
		CHECK_EQ(v.vram[0x7e2], 0x80);
	}
}
