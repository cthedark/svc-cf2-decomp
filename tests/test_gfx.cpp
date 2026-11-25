// SPDX-License-Identifier: MIT
// Override packs (src/gfx/): the pack reader and the renderer-side tile
// substitution. ROM-free: every tile here is made up.
#include "test.h"

#include "gfx/override.h"
#include "gfx/pack.h"
#include "ngpc/k2ge.h"

#include <cstdio>
#include <string>

using cf2::gfx::Pack;
using cf2::gfx::Tile;
using cf2::gfx::TileOverrides;
using ngpc::K2GE;

namespace {

Tile solid(int colour)
{
	Tile t{};
	const uint8_t b = uint8_t(colour * 0x55);
	t.fill(b);
	return t;
}

Tile stripes(uint8_t a, uint8_t b)
{
	Tile t{};
	for (int i = 0; i < 16; ++i)
		t[size_t(i)] = i & 2 ? a : b;
	return t;
}

std::string hex(const uint8_t *p, int n)
{
	std::string s;
	char buf[3];
	for (int i = 0; i < n; ++i) {
		std::snprintf(buf, sizeof buf, "%02x", p[i]);
		s += buf;
	}
	return s;
}

std::string key_hex(const Tile &t)
{
	char buf[17];
	std::snprintf(buf, sizeof buf, "%016llx", (unsigned long long)cf2::gfx::tile_key(t.data()));
	return buf;
}

void put_tile(K2GE &k, int slot, const Tile &t)
{
	for (int i = 0; i < 16; ++i)
		k.write(uint16_t(0x2000 + slot * 16 + i), t[size_t(i)]);
}

// Plane 1 shows slot `slot` at cell (0, 0) with palette 0 = colours 1-3 distinct.
void setup_screen(K2GE &k)
{
	k.reset();
	k.write(0x118, 0x80);
	k.write(0x280 + 2, 0x0f); k.write(0x280 + 3, 0x00);  // colour 1 red
	k.write(0x280 + 4, 0xf0); k.write(0x280 + 5, 0x00);  // colour 2 green
	k.write(0x280 + 6, 0x00); k.write(0x280 + 7, 0x0f);  // colour 3 blue
}

void map_cell(K2GE &k, int x, int slot)
{
	k.write(uint16_t(0x1000 + 2 * x), uint8_t(slot));
	k.write(uint16_t(0x1000 + 2 * x + 1), uint8_t(slot >> 8));
}

} // namespace

TEST_SUITE(gfx_pack)
{
	const Tile a = stripes(0x12, 0x34), b = stripes(0x56, 0x78), r = solid(3);
	const std::string doc = std::string(R"({"format":"cf2-gfx/1","name":"t","items":[)") +
	                        R"({"id":"one","tiles":[{"key":")" + key_hex(a) + R"(","data":")" + hex(r.data(), 16) +
	                        R"("},{"key":")" + key_hex(b) + R"(","data":")" + hex(r.data(), 16) +
	                        R"("}],"min_tiles":1,"hires":{"scale":4,"image":"one@4x.png"}}]})";
	Pack p;
	std::string err;
	CHECK(p.parse(doc, "packdir", &err));
	CHECK_EQ(p.items().size(), size_t(1));
	if (p.items().size() == 1) {
		const auto &it = p.items()[0];
		CHECK(it.id == "one");
		CHECK_EQ(it.tiles.size(), size_t(2));
		CHECK_EQ(it.min_tiles, 1);
		CHECK_EQ(it.hires_scale, 4);
		CHECK(it.tiles[0].key == cf2::gfx::tile_key(a.data()));
		CHECK(it.tiles[0].data == r);
	}
	// Refusals: wrong format, bad hex, duplicate key, min_tiles out of range.
	CHECK(!p.parse(R"({"format":"cf2-l10n/1","items":[]})", "", &err));
	CHECK(!p.parse(R"({"format":"cf2-gfx/1","items":[{"id":"x","tiles":[{"key":"zz","data":"00"}]}]})", "", &err));
	const std::string dup = std::string(R"({"format":"cf2-gfx/1","items":[{"id":"x","tiles":[)") + R"({"key":")" +
	                        key_hex(a) + R"(","data":")" + hex(r.data(), 16) + R"("},{"key":")" + key_hex(a) +
	                        R"(","data":")" + hex(r.data(), 16) + R"("}]}]})";
	CHECK(!p.parse(dup, "", &err));
	const std::string bad_min = std::string(R"({"format":"cf2-gfx/1","items":[{"id":"x","min_tiles":3,"tiles":[)") +
	                            R"({"key":")" + key_hex(a) + R"(","data":")" + hex(r.data(), 16) + R"("}]}]})";
	CHECK(!p.parse(bad_min, "", &err));
	// FNV-1a 64 of 16 zero bytes (a fixed value, so packs stay valid across builds).
	const Tile zero{};
	CHECK_EQ(cf2::gfx::tile_key(zero.data()), 0x88201fb960ff6465ull);  // same value as tools/gfx/gfxlib.py

	// A language file naming a picture pack that has not been built: loads, skips it, reports it.
	const std::string lang = "test_gfx_lang_missing.json";
	if (FILE *f = std::fopen(lang.c_str(), "wb")) {
		std::fputs(R"({"format":"cf2-l10n/1","language":"xx","strings":{},"graphics":["no_such_pack_dir"]})", f);
		std::fclose(f);
		Pack out;
		bool found = true;
		std::vector<std::string> missing;
		CHECK(cf2::gfx::load_language_graphics(lang, out, &found, &err, &missing));
		CHECK(!found);
		CHECK_EQ(missing.size(), size_t(1));
		CHECK(out.items().empty());
		std::remove(lang.c_str());
	}
}

TEST_SUITE(gfx_override)
{
	const Tile a = stripes(0x12, 0x34), b = stripes(0x56, 0x78);
	const Tile ra = solid(1), rb = solid(2);
	const std::string doc = std::string(R"({"format":"cf2-gfx/1","items":[{"id":"two","tiles":[)") + R"({"key":")" +
	                        key_hex(a) + R"(","data":")" + hex(ra.data(), 16) + R"("},{"key":")" + key_hex(b) +
	                        R"(","data":")" + hex(rb.data(), 16) + R"("}]}]})";
	Pack p;
	std::string err;
	CHECK(p.parse(doc, "", &err));
	K2GE k;
	setup_screen(k);
	TileOverrides ovr(p);
	ovr.install(k);
	CHECK(k.render_hook == &ovr);
	uint16_t line[160];

	// Only one of the item's two tiles loaded: the item stays off, VRAM is drawn.
	put_tile(k, 5, a);
	map_cell(k, 0, 5);
	k.render_line(0, line);
	CHECK(ovr.active_items().empty());
	CHECK(ovr.chars == nullptr);
	uint16_t plain[160];
	k.render_hook = nullptr;
	k.render_line(0, plain);
	k.render_hook = &ovr;
	for (int x = 0; x < 16; ++x)
		CHECK_EQ(line[x], plain[x]);

	// Both loaded: slot 5 draws the replacement (solid colour 1 = red), slot 9 colour 2.
	put_tile(k, 9, b);
	map_cell(k, 1, 9);
	k.render_line(0, line);
	CHECK_EQ(ovr.active_items().size(), size_t(1));
	for (int x = 0; x < 8; ++x)
		CHECK_EQ(line[x], uint16_t(0x000f));
	for (int x = 8; x < 16; ++x)
		CHECK_EQ(line[x], uint16_t(0x00f0));
	// The CPU's view is unchanged.
	CHECK_EQ(k.read(0x2000 + 5 * 16), a[0]);
	CHECK(ovr.slot_source(5) == std::make_pair(0, 0));
	CHECK(ovr.slot_source(9) == std::make_pair(0, 1));

	// A tile rewritten by the game mid-frame shows from the next line on.
	put_tile(k, 9, solid(3));
	k.render_line(1, line);
	CHECK(ovr.active_items().empty());
	CHECK_EQ(line[8], uint16_t(0x0f00));  // colour 3 = blue, the game's own tile

	// Uninstalled: plain VRAM.
	put_tile(k, 9, b);
	ovr.uninstall(k);
	CHECK(k.render_hook == nullptr);
	k.render_line(0, line);
	for (int x = 0; x < 8; ++x)
		CHECK_EQ(line[x], plain[x]);
	CHECK(ovr.ever_active()[0]);

	// "require": a key that gates the item but replaces nothing.
	const std::string req = std::string(R"({"format":"cf2-gfx/1","items":[{"id":"r","tiles":[)") + R"({"key":")" +
	                        key_hex(a) + R"(","data":")" + hex(ra.data(), 16) + R"("}],"require":[")" + key_hex(b) +
	                        R"("]}]})";
	Pack p2;
	CHECK(p2.parse(req, "", &err));
	CHECK_EQ(p2.items()[0].min_tiles, 2);
	K2GE k2;
	setup_screen(k2);
	TileOverrides o2(p2);
	o2.install(k2);
	put_tile(k2, 5, a);
	map_cell(k2, 0, 5);
	put_tile(k2, 9, b);
	map_cell(k2, 1, 9);
	k2.render_line(0, line);
	CHECK_EQ(line[0], uint16_t(0x000f));  // slot 5 replaced
	uint16_t plain2[160];
	k2.render_hook = nullptr;
	k2.render_line(0, plain2);
	k2.render_hook = &o2;
	for (int x = 8; x < 16; ++x)
		CHECK_EQ(line[x], plain2[x]);  // slot 9 (required) drawn as the game wrote it
	put_tile(k2, 9, solid(0));     // the required tile goes: the item goes off
	k2.render_line(0, line);
	CHECK(o2.active_items().empty());

	// "solo": replaced while the item is off (its other tile is not loaded).
	const std::string solo = std::string(R"({"format":"cf2-gfx/1","items":[{"id":"s","tiles":[)") + R"({"key":")" +
	                         key_hex(a) + R"(","data":")" + hex(ra.data(), 16) + R"(","solo":true},{"key":")" +
	                         key_hex(b) + R"(","data":")" + hex(rb.data(), 16) + R"("}]}]})";
	Pack p3;
	CHECK(p3.parse(solo, "", &err));
	CHECK(p3.items()[0].tiles[0].solo);
	K2GE k3;
	setup_screen(k3);
	TileOverrides o3(p3);
	o3.install(k3);
	put_tile(k3, 5, a);
	map_cell(k3, 0, 5);
	k3.render_line(0, line);
	CHECK(o3.active_items().empty());
	CHECK_EQ(line[0], uint16_t(0x000f));
}

TEST_SUITE(gfx_override_cells)
{
	// A position-keyed solo tile: replaced in plane 1 cell 1 only; the same tile
	// in cell 0 keeps the game's picture, and no item needs to be active.
	const Tile a = stripes(0x12, 0x34), b = stripes(0x56, 0x78);
	const Tile ra = solid(1);
	const std::string doc = std::string(R"({"format":"cf2-gfx/1","items":[{"id":"c","tiles":[)") + R"({"key":")" +
	                        key_hex(a) + R"(","data":")" + hex(ra.data(), 16) + R"(","solo":true,"cells":[[1,1]]},{"key":")" +
	                        key_hex(b) + R"(","data":")" + hex(ra.data(), 16) + R"("}]}]})";
	Pack p;
	std::string err;
	CHECK(p.parse(doc, "", &err));
	CHECK_EQ(p.items()[0].tiles[0].cells.size(), size_t(1));
	CHECK_EQ(int(p.items()[0].tiles[0].cells[0]), 1);
	K2GE k;
	setup_screen(k);
	TileOverrides ovr(p);
	ovr.install(k);
	put_tile(k, 5, a);
	map_cell(k, 0, 5);
	map_cell(k, 1, 5);
	uint16_t line[160], plain[160];
	k.render_line(0, line);
	k.render_hook = nullptr;
	k.render_line(0, plain);
	k.render_hook = &ovr;
	CHECK(ovr.active_items().empty());
	CHECK(ovr.chars == nullptr);  // never in the character shadow
	for (int x = 0; x < 8; ++x)
		CHECK_EQ(line[x], plain[x]);
	for (int x = 8; x < 16; ++x)
		CHECK_EQ(line[x], uint16_t(0x000f));
	// The game moves the tile away from cell 1: the cell shows the game's tile again.
	put_tile(k, 6, b);
	map_cell(k, 1, 6);
	k.render_line(0, line);
	CHECK(ovr.cell_chars[0] == nullptr);
	// Two items name the same tile in the same cell (highlighted buttons of one
	// menu row): the active one is drawn, though the other comes first.
	{
		const Tile rb = solid(2), c = stripes(0x9a, 0xbc);
		const std::string two = std::string(R"({"format":"cf2-gfx/1","items":[)") + R"({"id":"x","tiles":[{"key":")" +
		                        key_hex(a) + R"(","data":")" + hex(ra.data(), 16) + R"(","cells":[[1,0]]},{"key":")" +
		                        key_hex(b) + R"(","data":")" + hex(ra.data(), 16) + R"("}]},)" +
		                        R"({"id":"y","tiles":[{"key":")" + key_hex(a) + R"(","data":")" + hex(rb.data(), 16) +
		                        R"(","cells":[[1,0]]},{"key":")" + key_hex(c) + R"(","data":")" + hex(rb.data(), 16) +
		                        R"("}]}]})";
		Pack p2;
		CHECK(p2.parse(two, "", &err));
		K2GE k2;
		setup_screen(k2);
		TileOverrides o2(p2);
		o2.install(k2);
		put_tile(k2, 5, a);
		map_cell(k2, 0, 5);
		put_tile(k2, 6, c);  // y's other tile: y is active, x is not
		k2.render_line(0, line);
		CHECK_EQ(o2.active_items().size(), size_t(1));
		CHECK_EQ(line[0], uint16_t(0x00f0));
	}
	// Refused: plane 3, cell out of range.
	Pack bad;
	CHECK(!bad.parse(std::string(R"({"format":"cf2-gfx/1","items":[{"id":"c","tiles":[{"key":")") + key_hex(a) +
	                     R"(","data":")" + hex(ra.data(), 16) + R"(","cells":[[3,1]]}]}]})",
	                 "", &err));
	CHECK(!bad.parse(std::string(R"({"format":"cf2-gfx/1","items":[{"id":"c","tiles":[{"key":")") + key_hex(a) +
	                     R"(","data":")" + hex(ra.data(), 16) + R"(","cells":[[1,1024]]}]}]})",
	                 "", &err));
}
