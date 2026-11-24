// SPDX-License-Identifier: MIT
// The high-resolution renderer (src/hires/): per-line record, compositor exactness
// against the native K2GE renderer, filters, cf2-gfx/2 packs and pack art.
// ROM-free: all VRAM here is made up (seeded pseudo-random).
#include "test.h"

#include "gfx/override.h"
#include "gfx/pack.h"
#include "hires/art.h"
#include "hires/filter.h"
#include "hires/record.h"
#include "hires/render.h"
#include "ngpc/k2ge.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace cf2::hires;
using ngpc::K2GE;
using ngpc::kScreenH;
using ngpc::kScreenW;

namespace {

struct Rng {
	uint32_t s;
	uint32_t next()
	{
		s = s * 1664525u + 1013904223u;
		return s >> 8;
	}
	int below(int n) { return int(next() % uint32_t(n)); }
};

// A random but plausible screen: tiles, both maps, palettes, chained and flipped
// sprites of all priorities, scroll, window, plane swap; compat/NEG on request.
void random_vram(K2GE &k, Rng &r, bool compat, bool neg)
{
	k.reset();
	for (int i = 0x2000; i < 0x4000; ++i)
		k.vram[size_t(i)] = uint8_t(r.next());
	for (int t = 0; t < 512; t += 7)  // some tiles with lots of colour 0
		for (int b = 0; b < 16; ++b)
			k.vram[size_t(0x2000 + t * 16 + b)] &= 0x33;
	for (int i = 0x1000; i < 0x2000; i += 2) {
		const uint16_t e = uint16_t(r.next());
		k.vram[size_t(i)] = uint8_t(e);
		k.vram[size_t(i + 1)] = uint8_t(e >> 8);
	}
	for (int i = 0x200; i < 0x400; i += 2) {
		k.vram[size_t(i)] = uint8_t(r.next());
		k.vram[size_t(i + 1)] = uint8_t(r.next() & 0x0f);
	}
	for (int i = 0x100; i < 0x118; ++i)
		k.vram[size_t(i)] = uint8_t(r.next() & 7);
	k.vram[0x118] = uint8_t(0x80 | r.below(8));
	for (int s = 0; s < 64; ++s) {
		uint16_t d = uint16_t(r.next());
		if (r.below(3) == 0)
			d &= uint16_t(~0x0600);  // more unchained sprites
		k.vram[size_t(0x800 + s * 4)] = uint8_t(d);
		k.vram[size_t(0x801 + s * 4)] = uint8_t(d >> 8);
		k.vram[size_t(0x802 + s * 4)] = uint8_t(d & 0x0400 ? (r.below(3) - 1) * 8 : r.below(256));
		k.vram[size_t(0x803 + s * 4)] = uint8_t(d & 0x0200 ? (r.below(3) - 1) * 8 : r.below(256));
		k.vram[size_t(0xc00 + s)] = uint8_t(r.below(16));
	}
	k.vram[0x020] = uint8_t(r.below(256));
	k.vram[0x021] = uint8_t(r.below(256));
	k.vram[0x002] = uint8_t(r.below(40));
	k.vram[0x003] = uint8_t(r.below(30));
	k.vram[0x004] = uint8_t(100 + r.below(156));
	k.vram[0x005] = uint8_t(90 + r.below(166));
	k.vram[0x012] = uint8_t(r.below(8) | (neg ? 0x80 : 0));
	k.vram[0x030] = uint8_t(r.below(2) ? 0x80 : 0);
	for (int i = 0x032; i <= 0x035; ++i)
		k.vram[size_t(i)] = uint8_t(r.next());
	k.vram[0x7e2] = compat ? 0x80 : 0;
}

// Mid-frame changes of every kind the record must follow.
void mutate(K2GE &k, Rng &r)
{
	switch (r.below(7)) {
	case 0: k.vram[size_t(0x200 + r.below(0x200))] = uint8_t(r.next() & 0x0f); break;  // palette
	case 1: k.vram[size_t(0x032 + r.below(4))] = uint8_t(r.next()); break;            // scroll
	case 2: k.vram[size_t(0x2000 + r.below(0x2000))] = uint8_t(r.next()); break;      // character
	case 3: k.vram[size_t(0x1000 + r.below(0x1000))] = uint8_t(r.next()); break;      // map
	case 4: k.vram[size_t(0x800 + r.below(0x100))] = uint8_t(r.next()); break;        // sprites
	case 5: k.vram[0x030] ^= 0x80; break;                                               // plane swap
	default: k.vram[size_t(0x002 + r.below(4))] = uint8_t(r.next()); break;            // window
	}
}

// Draws one native frame through the K2GE with the record installed,
// changing state between lines; returns it as 0x00RRGGBB.
std::vector<uint32_t> native_frame(K2GE &k, FrameRecord &rec, Rng &r, int changes_per_line_x100)
{
	std::vector<uint32_t> fb(size_t(kScreenW * kScreenH));
	uint16_t line[kScreenW];
	k.line_tap = &rec;
	for (int y = 0; y < kScreenH; ++y) {
		if (y > 0 && r.below(100) < changes_per_line_x100)
			mutate(k, r);
		k.render_line(y, line);
		for (int x = 0; x < kScreenW; ++x)
			fb[size_t(y * kScreenW + x)] = ngpc::rgb12_to_rgb24(line[x]);
	}
	k.line_tap = nullptr;
	return fb;
}

int compare_scaled(const std::vector<uint32_t> &native, const std::vector<uint32_t> &hi, int n)
{
	std::vector<uint32_t> ref(hi.size());
	scale_nearest(native.data(), n, ref.data(), kScreenW * n);
	int bad = 0;
	for (size_t i = 0; i < ref.size(); ++i)
		bad += ref[i] != hi[i];
	return bad;
}

std::string hex(const uint8_t *p, int n)
{
	std::string s;
	char b[3];
	for (int i = 0; i < n; ++i) {
		std::snprintf(b, sizeof b, "%02x", p[i]);
		s += b;
	}
	return s;
}

std::string key_hex(uint64_t k)
{
	char b[17];
	std::snprintf(b, sizeof b, "%016llx", (unsigned long long)k);
	return b;
}

std::string tmpdir(const char *name)
{
	const auto d = std::filesystem::temp_directory_path() / name;
	std::filesystem::create_directories(d);
	return d.string();
}

void write_file(const std::string &path, const std::string &bytes)
{
	std::ofstream f(path, std::ios::binary);
	f << bytes;
}

std::string pgm(int w, int h, const std::vector<uint8_t> &v)
{
	std::string s = "P5\n" + std::to_string(w) + " " + std::to_string(h) + "\n3\n";
	s.append(reinterpret_cast<const char *>(v.data()), v.size());
	return s;
}

} // namespace

TEST_SUITE(hires_record)
{
	K2GE k;
	Rng r{ 1 };
	random_vram(k, r, false, false);
	FrameRecord rec;
	rec.collect_stats = true;
	k.line_tap = &rec;
	uint16_t line[kScreenW];
	for (int y = 0; y < kScreenH; ++y) {
		if (y == 40)
			k.vram[0x281] = uint8_t((k.vram[0x281] + 1) & 0x0f);  // a palette change
		if (y == 60)
			k.vram[0x2000 + 5 * 16 + 3] ^= 0xff;  // slot 5
		if (y == 61)
			k.vram[0x1000 + 2 * 77] ^= 0x01;  // map entry 77
		if (y == 90)
			k.vram[0x034] += 3;  // plane 2 scroll X
		k.render_line(y, line);
	}
	k.line_tap = nullptr;
	CHECK(rec.complete());
	CHECK_EQ(rec.line(39).pal[0x81], rec.line(0).pal[0x81]);
	CHECK(rec.line(40).pal[0x81] != rec.line(39).pal[0x81]);
	CHECK_EQ(rec.line(90).regs[0x34], uint8_t(rec.line(89).regs[0x34] + 3));
	// Changes logged: slot 5 raw + drawn at line 60, map entry 77 at 61.
	int raw = 0, drawn = 0, map = 0;
	for (const Change &c : rec.changes()) {
		if (c.kind == Change::RawChar) { CHECK_EQ(c.line, 60); CHECK_EQ(c.index, 5); ++raw; }
		if (c.kind == Change::DrawnChar) { CHECK_EQ(c.line, 60); ++drawn; }
		if (c.kind == Change::MapEntry) { CHECK_EQ(c.line, 61); CHECK_EQ(c.index, 77); ++map; }
	}
	CHECK_EQ(raw, 1);
	CHECK_EQ(drawn, 1);
	CHECK_EQ(map, 1);
	const RecordStats &st = rec.stats();
	CHECK_EQ(st.frames, 1u);
	CHECK_EQ(st.lines[RecordStats::Palette], 1u);
	CHECK_EQ(st.lines[RecordStats::Scroll], 1u);
	CHECK_EQ(st.lines[RecordStats::RawChars], 1u);
	CHECK_EQ(st.lines[RecordStats::Map], 1u);
	CHECK_EQ(st.first_line[RecordStats::Palette], 40);
	// Starting mid-frame records nothing until the next line 0.
	FrameRecord late;
	late.on_line(5, k);
	CHECK(!late.complete());
	late.record_static(k);
	CHECK(late.complete());
	CHECK(late.changes().empty());
}

TEST_SUITE(hires_exact)
{
	// Every scale, colour and K1GE mode, NEG on and off, with and without
	// mid-frame changes: the nearest render equals the native frame scaled.
	int frames = 0, bad_frames = 0;
	for (int seed = 1; seed <= 24; ++seed) {
		Rng r{ uint32_t(seed * 7919) };
		K2GE k;
		random_vram(k, r, seed % 5 == 0, seed % 4 == 0);
		FrameRecord rec;
		const auto native = native_frame(k, rec, r, seed % 3 == 0 ? 0 : 20);
		CHECK(rec.complete());
		for (int n = 1; n <= 8; ++n) {
			Renderer ren;
			ren.set_scale(n);
			std::vector<uint32_t> hi(size_t(kScreenW * n * kScreenH * n));
			ren.render(rec, hi.data(), kScreenW * n);
			const int bad = compare_scaled(native, hi, n);
			++frames;
			if (bad) {
				++bad_frames;
				std::fprintf(stderr, "hires_exact: seed %d scale %d: %d pixels differ\n", seed, n, bad);
			}
		}
	}
	CHECK_EQ(bad_frames, 0);
	CHECK_EQ(frames, 24 * 8);
}

TEST_SUITE(hires_exact_overrides)
{
	// An override pack replacing slot tiles and position-keyed cells: the hi-res
	// frame (nearest) still equals the native frame the K2GE draws with it.
	Rng r{ 4242 };
	K2GE k;
	random_vram(k, r, false, false);
	std::string json = "{\"format\":\"cf2-gfx/1\",\"items\":[{\"id\":\"a\",\"tiles\":[";
	for (int s = 10; s < 14; ++s) {
		uint8_t rep[16];
		for (auto &b : rep)
			b = uint8_t(r.next());
		json += std::string(s > 10 ? "," : "") + "{\"key\":\"" + key_hex(cf2::gfx::tile_key(&k.vram[size_t(0x2000 + s * 16)])) +
		        "\",\"data\":\"" + hex(rep, 16) + "\"}";
	}
	// Position-keyed: the tile of plane 1 cell 0's slot, only in that cell.
	const int slot0 = (k.vram[0x1000] | k.vram[0x1001] << 8) & 0x1ff;
	uint8_t rep[16];
	std::memset(rep, 0xe4, 16);
	json += ",{\"key\":\"" + key_hex(cf2::gfx::tile_key(&k.vram[size_t(0x2000 + slot0 * 16)])) + "\",\"data\":\"" +
	        hex(rep, 16) + "\",\"cells\":[[1,0]],\"solo\":true}]}]}";
	cf2::gfx::Pack pack;
	std::string err;
	CHECK(pack.parse(json, ".", &err));
	cf2::gfx::TileOverrides ovr(pack);
	ovr.install(k);
	FrameRecord rec;
	const auto native = native_frame(k, rec, r, 10);
	CHECK(rec.start().cell_count > 0 || rec.changes().size() > 0);
	for (int n : { 1, 2, 3, 4 }) {
		Renderer ren;
		ren.set_scale(n);
		std::vector<uint32_t> hi(size_t(kScreenW * n * kScreenH * n));
		ren.render(rec, hi.data(), kScreenW * n);
		CHECK_EQ(compare_scaled(native, hi, n), 0);
	}
	ovr.uninstall(k);
}

TEST_SUITE(hires_filter)
{
	// Solid and (one pass) checkerboard tiles are unchanged by EPX.
	uint8_t grid[kGrid * kGrid];
	HiTile t;
	for (int n = 2; n <= 8; ++n) {
		for (int i = 0; i < kGrid * kGrid; ++i)
			grid[i] = uint8_t(((i % kGrid) + (i / kGrid)) & 1 ? 2 : 1);
		filter_tile(Filter::Epx, grid, n, t);
		HiTile ref;
		filter_tile(Filter::Nearest, grid, n, ref);
		if (n <= 3)  // one pass; cascades (Scale4x = Scale2x twice) round the checks
			CHECK(t.idx == ref.idx);
		std::memset(grid, 3, sizeof grid);
		filter_tile(Filter::Epx, grid, n, t);
		CHECK_EQ(int(t.size), 8 * n);
		bool all3 = true;
		for (uint8_t v : t.idx)
			all3 &= v == 3;
		CHECK(all3);
	}
	// A diagonal edge: colour 1 below the anti-diagonal x + y >= 7 of the tile,
	// 0 above. Scale2x (worked by hand from the rule): the pixel at (4,3) (E=0,
	// B=0 above, D=0 left, F=1 right, H=1 below) -> E3 (bottom right) = F = 1,
	// the others stay 0; nearest would make all four 0.
	for (int y = 0; y < kGrid; ++y)
		for (int x = 0; x < kGrid; ++x)
			grid[y * kGrid + x] = uint8_t((x - kRing) + (y - kRing) >= 8 ? 1 : 0);
	filter_tile(Filter::Epx, grid, 2, t);
	CHECK_EQ(t.idx[size_t(6 * 16 + 8)], 0);   // (4,3) top-left
	CHECK_EQ(t.idx[size_t(6 * 16 + 9)], 0);   // top-right
	CHECK_EQ(t.idx[size_t(7 * 16 + 8)], 0);   // bottom-left
	CHECK_EQ(t.idx[size_t(7 * 16 + 9)], 1);   // bottom-right: smoothed
	// Ring values from another palette (4-7) never reach the output.
	for (int i = 0; i < kGrid * kGrid; ++i)
		grid[i] = 6;
	for (int y = 0; y < 8; ++y)
		for (int x = 0; x < 8; ++x)
			grid[(y + kRing) * kGrid + x + kRing] = uint8_t(x == 0 || y == 0 ? 2 : 1);
	for (int n = 2; n <= 8; ++n) {
		filter_tile(Filter::Epx, grid, n, t);
		bool ok = true;
		for (uint8_t v : t.idx)
			ok &= v >= 1 && v <= 3;
		CHECK(ok);
	}
	Filter f;
	CHECK(parse_filter("epx", &f) && f == Filter::Epx);
	CHECK(parse_filter("nearest", &f) && f == Filter::Nearest);
	CHECK(!parse_filter("xbrz", &f));
}

TEST_SUITE(hires_netpbm)
{
	Image img;
	std::string err;
	const std::string p5 = "P5\n# c\n2 1\n3\n\x01\x03";
	CHECK(parse_netpbm(std::vector<uint8_t>(p5.begin(), p5.end()), img, &err));
	CHECK_EQ(img.w, 2);
	CHECK_EQ(img.channels, 1);
	CHECK_EQ(int(img.px[1]), 3);
	const std::string p6 = "P6 1 1 255\n\x10\x20\x30";
	CHECK(parse_netpbm(std::vector<uint8_t>(p6.begin(), p6.end()), img, &err));
	CHECK_EQ(img.channels, 3);
	const std::string bad = "P5 4 4 3\n\x01";
	CHECK(!parse_netpbm(std::vector<uint8_t>(bad.begin(), bad.end()), img, &err));
	const std::string png = "\x89PNG";
	CHECK(!parse_netpbm(std::vector<uint8_t>(png.begin(), png.end()), img, &err));
}

TEST_SUITE(hires_pack_v2)
{
	cf2::gfx::Pack p;
	std::string err;
	const std::string k1 = "00000000000000a1", k2 = "00000000000000a2", k3 = "00000000000000a3";
	const std::string data(32, '0');
	// /1 still reads; /2 keys rejected silently in /1 (ignored).
	CHECK(p.parse("{\"format\":\"cf2-gfx/1\",\"items\":[{\"id\":\"x\",\"tiles\":[{\"key\":\"" + k1 + "\",\"data\":\"" +
	                  data + "\"}]}]}",
	              ".", &err));
	CHECK_EQ(p.format_version(), 1);
	// /1 needs data.
	CHECK(!p.parse("{\"format\":\"cf2-gfx/1\",\"items\":[{\"id\":\"x\",\"tiles\":[{\"key\":\"" + k1 + "\"}]}]}", ".", &err));
	// /2: art-only tiles, at, palettes, detail; art keys count as require.
	const std::string v2 = "{\"format\":\"cf2-gfx/2\",\"items\":[{\"id\":\"pic\",\"hires\":{\"scale\":2,\"image\":\"p.pgm\","
	                       "\"detail\":\"p.ppm\",\"palette\":[\"fff\",\"888\",\"0\"]},\"tiles\":["
	                       "{\"key\":\"" + k1 + "\",\"data\":\"" + data + "\",\"at\":[1,0]},"
	                       "{\"key\":\"" + k2 + "\",\"at\":[0,1],\"palette\":[\"f\",\"f0\",\"f00\"]},"
	                       "{\"key\":\"" + k3 + "\",\"cells\":[[1,5]]},{\"key\":\"" + k3 + "\",\"cells\":[[1,6]]}]}]}";
	CHECK(p.parse(v2, "/d", &err));
	CHECK_EQ(p.format_version(), 2);
	const auto &it = p.items()[0];
	CHECK_EQ(it.tiles.size(), size_t(1));
	CHECK_EQ(it.art_tiles.size(), size_t(3));
	CHECK_EQ(it.require.size(), size_t(2));  // k2, k3 once
	CHECK_EQ(it.min_tiles, 3);
	CHECK_EQ(it.tiles[0].at_col, 1);
	CHECK_EQ(it.art_tiles[0].at_row, 1);
	CHECK(it.art_tiles[0].has_palette && it.art_tiles[0].palette[2] == 0xf00);
	CHECK_EQ(it.art_tiles[1].at_col, 2);  // default: list position
	CHECK(it.hires_has_palette && it.hires_palette[0] == 0xfff);
	CHECK(it.hires_detail == (std::filesystem::path("/d") / "p.ppm").string());
	// A key with data listed twice, or with data and without: refused.
	CHECK(!p.parse("{\"format\":\"cf2-gfx/2\",\"items\":[{\"id\":\"x\",\"hires\":{\"scale\":2,\"image\":\"a\"},\"tiles\":["
	               "{\"key\":\"" + k1 + "\",\"data\":\"" + data + "\"},{\"key\":\"" + k1 + "\"}]}]}",
	               ".", &err));
	// Art-only tiles need hires; scale 2-8.
	CHECK(!p.parse("{\"format\":\"cf2-gfx/2\",\"items\":[{\"id\":\"x\",\"tiles\":[{\"key\":\"" + k1 + "\"}]}]}", ".", &err));
	CHECK(!p.parse("{\"format\":\"cf2-gfx/2\",\"items\":[{\"id\":\"x\",\"hires\":{\"scale\":9,\"image\":\"a\"},\"tiles\":[{\"key\":\"" +
	                   k1 + "\"}]}]}",
	               ".", &err));
	CHECK(!p.parse("{\"format\":\"cf2-gfx/3\",\"items\":[]}", ".", &err));
}

TEST_SUITE(hires_pack_art)
{
	// A one-tile picture at S = 2 (a 16x16 diagonal of index 2 on 1) replaces slot 7
	// wherever the map shows it; scale 4 resamples it. Detail is used only with
	// the authored palette.
	Rng r{ 99 };
	K2GE k;
	random_vram(k, r, false, false);
	k.vram[0x030] = 0;       // plane 1 in front
	k.vram[0x032] = k.vram[0x033] = 0;
	k.vram[0x002] = k.vram[0x003] = 0;
	k.vram[0x004] = 160;
	k.vram[0x005] = 152;
	k.vram[0x012] = 0;
	for (int s = 0; s < 64; ++s)
		k.vram[size_t(0x801 + s * 4)] &= 0xe7;  // sprites hidden
	for (int c = 0; c < 1024; ++c) {          // plane 1: slot 7, palette 3, no flip
		k.vram[size_t(0x1000 + c * 2)] = 7;
		k.vram[size_t(0x1001 + c * 2)] = 3 << 1;
	}
	const std::string dir = tmpdir("cf2_hires_test_art");
	std::vector<uint8_t> idx(16 * 16);
	std::string ppm = "P6\n16 16\n255\n";
	for (int y = 0; y < 16; ++y)
		for (int x = 0; x < 16; ++x) {
			idx[size_t(y * 16 + x)] = x == y ? 2 : 1;
			ppm += char(x * 16);
			ppm += char(y * 16);
			ppm += char(0x40);
		}
	write_file(dir + "/t.pgm", pgm(16, 16, idx));
	write_file(dir + "/t.ppm", ppm);
	auto col = [&](int i) { return uint16_t(k.vram[size_t(0x280 + 3 * 8 + i * 2)] | k.vram[size_t(0x281 + 3 * 8 + i * 2)] << 8); };
	char pal[64];
	std::snprintf(pal, sizeof pal, "[\"%x\",\"%x\",\"%x\"]", col(1), col(2), col(3));
	const std::string json = "{\"format\":\"cf2-gfx/2\",\"items\":[{\"id\":\"t\",\"hires\":{\"scale\":2,\"image\":\"t.pgm\","
	                         "\"detail\":\"t.ppm\",\"palette\":" + std::string(pal) + "},\"tiles\":[{\"key\":\"" +
	                         key_hex(cf2::gfx::tile_key(&k.vram[0x2000 + 7 * 16])) + "\"}]}]}";
	write_file(dir + "/pack.json", json);
	cf2::gfx::Pack pack;
	std::string err;
	CHECK(pack.load(dir, &err));
	PackArt art;
	CHECK(art.load(pack, &err));
	CHECK_EQ(art.tile_count(), size_t(1));
	FrameRecord rec;
	rec.record_static(k);
	Renderer ren;
	ren.set_art(&art);
	ren.set_scale(4);
	std::vector<uint32_t> hi(size_t(640 * 608));
	ren.render(rec, hi.data(), 640);
	// Pixel (x, y) of cell (0,0) at scale 4 = art pixel (x/2, y/2): the detail RGB.
	CHECK_EQ(hi[size_t(0 * 640 + 0)], uint32_t(0x000040));
	CHECK_EQ(hi[size_t(9 * 640 + 3)], uint32_t((3 / 2 * 16) << 16 | (9 / 2 * 16) << 8 | 0x40));
	CHECK(ren.stats().pack > 0);
	CHECK(ren.stats().detail > 0);
	// Another palette: indexed art with the live palette.
	k.vram[0x280 + 3 * 8 + 2] ^= 0x01;
	rec.record_static(k);
	ren.render(rec, hi.data(), 640);
	const uint32_t c1 = ngpc::rgb12_to_rgb24(col(1)), c2 = ngpc::rgb12_to_rgb24(col(2));
	CHECK_EQ(hi[size_t(0 * 640 + 0)], c2);  // diagonal
	CHECK_EQ(hi[size_t(0 * 640 + 3)], c1);
	CHECK_EQ(hi[size_t(5 * 640 + 5)], c2);  // art (2,2) diagonal
	CHECK_EQ(hi[size_t(5 * 640 + 9)], c1);
	CHECK_EQ(art.active_items().size(), size_t(1));
}

TEST_SUITE(hires_pack_nearest)
{
	// The contract: a pack made of nearest upscales of every tile gives the same
	// frame as the nearest filter (here: every slot, S = 3, drawn at 3 and 6).
	Rng r{ 5150 };
	K2GE k;
	random_vram(k, r, false, false);
	const std::string dir = tmpdir("cf2_hires_test_nearest");
	const int S = 3, ts = 8 * S;
	std::vector<uint8_t> img(size_t(512 * ts * ts));
	std::string json = "{\"format\":\"cf2-gfx/2\",\"items\":[";
	std::vector<uint64_t> seen;
	int items = 0;
	for (int s = 0; s < 512; ++s) {
		const uint8_t *t = &k.vram[size_t(0x2000 + s * 16)];
		const uint64_t key = cf2::gfx::tile_key(t);
		bool dup = false;
		for (uint64_t q : seen)
			dup |= q == key;
		if (dup)
			continue;
		seen.push_back(key);
		std::vector<uint8_t> one(size_t(ts * ts));
		for (int y = 0; y < ts; ++y)
			for (int x = 0; x < ts; ++x) {
				const uint16_t bits = uint16_t(t[(y / S) * 2] | t[(y / S) * 2 + 1] << 8);
				one[size_t(y * ts + x)] = uint8_t(K2GE::row_pixel(bits, x / S, false));
			}
		const std::string name = "t" + std::to_string(s) + ".pgm";
		write_file(dir + "/" + name, pgm(ts, ts, one));
		json += std::string(items++ ? "," : "") + "{\"id\":\"s" + std::to_string(s) + "\",\"hires\":{\"scale\":3,\"image\":\"" +
		        name + "\"},\"tiles\":[{\"key\":\"" + key_hex(key) + "\",\"solo\":true}]}";
	}
	json += "]}";
	write_file(dir + "/pack.json", json);
	cf2::gfx::Pack pack;
	std::string err;
	CHECK(pack.load(dir, &err));
	PackArt art;
	CHECK(art.load(pack, &err));
	FrameRecord rec;
	const auto native = native_frame(k, rec, r, 15);
	for (int n : { 3, 6 }) {
		Renderer ren;
		ren.set_art(&art);
		ren.set_scale(n);
		std::vector<uint32_t> hi(size_t(kScreenW * n * kScreenH * n));
		ren.render(rec, hi.data(), kScreenW * n);
		CHECK_EQ(compare_scaled(native, hi, n), 0);
		CHECK(ren.stats().pack > 0);
	}
	// Two renderers sharing one PackArt: B must not keep the selection A left
	// after A's mid-frame update (cf2-hires-check's per-scale checkers do this).
	{
		Renderer a, b;
		a.set_art(&art);
		b.set_art(&art);
		a.set_scale(2);
		b.set_scale(3);
		K2GE k2 = k;  // tiles of the pack, except slots 0-63 (new, no art)
		Rng r2{ 77 };
		for (int i = 0x2000; i < 0x2400; ++i)
			k2.vram[size_t(i)] = uint8_t(r2.next());
		// Plane 1 in front, all slot 0, full window, no sprites: slot 0 fills the screen.
		k2.vram[0x030] = 0;
		k2.vram[0x002] = k2.vram[0x003] = 0;
		k2.vram[0x004] = 160;
		k2.vram[0x005] = 152;
		k2.vram[0x012] &= 0x7f;
		for (int c = 0; c < 1024; ++c)
			k2.vram[size_t(0x1000 + 2 * c)] = k2.vram[size_t(0x1001 + 2 * c)] = 0;
		for (int sp = 0; sp < 64; ++sp)
			k2.vram[size_t(0x801 + sp * 4)] &= 0xe7;
		FrameRecord f1;
		const auto n1 = native_frame(k2, f1, r2, 0);  // no changes: both prime on it
		std::vector<uint32_t> ha(size_t(320 * 304)), hb(size_t(480 * 456));
		a.render(f1, ha.data(), 320);
		b.render(f1, hb.data(), 480);
		FrameRecord f2;
		// Same start; from line 40 slots 0-63 hold tiles with art. A's update
		// there must not leave B drawing that art above line 40.
		uint16_t line[kScreenW];
		std::vector<uint32_t> n2(size_t(kScreenW * kScreenH));
		k2.line_tap = &f2;
		for (int y = 0; y < kScreenH; ++y) {
			if (y == 40)  // slots 0-63 now show tiles that have art
				std::memcpy(&k2.vram[0x2000], &k2.vram[0x2400], 0x400);
			k2.render_line(y, line);
			for (int x = 0; x < kScreenW; ++x)
				n2[size_t(y * kScreenW + x)] = ngpc::rgb12_to_rgb24(line[x]);
		}
		k2.line_tap = nullptr;
		a.render(f2, ha.data(), 320);
		b.render(f2, hb.data(), 480);
		CHECK_EQ(compare_scaled(n2, ha, 2), 0);
		CHECK_EQ(compare_scaled(n2, hb, 3), 0);
		(void)n1;
	}
	(void)img;
}
