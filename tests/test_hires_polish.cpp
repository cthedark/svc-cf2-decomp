// SPDX-License-Identifier: MIT
// Phase 7 polish (docs/upscale.md, "Polish"): PNG art, the cross-layer edge pass and
// the EPX filter at odd scales. ROM-free.
#include "test.h"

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

namespace {

uint32_t crc32(const uint8_t *p, size_t n)
{
	uint32_t c = 0xffffffffu;
	for (size_t i = 0; i < n; ++i) {
		c ^= p[i];
		for (int k = 0; k < 8; ++k)
			c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
	}
	return ~c;
}

void be32(std::vector<uint8_t> &v, uint32_t x)
{
	for (int s = 24; s >= 0; s -= 8)
		v.push_back(uint8_t(x >> s));
}

void chunk(std::vector<uint8_t> &out, const char *type, const std::vector<uint8_t> &data)
{
	be32(out, uint32_t(data.size()));
	std::vector<uint8_t> td(type, type + 4);
	td.insert(td.end(), data.begin(), data.end());
	out.insert(out.end(), td.begin(), td.end());
	be32(out, crc32(td.data(), td.size()));
}

// A PNG with stored (uncompressed) deflate blocks. rows: already packed scanlines
// without the filter byte.
std::vector<uint8_t> png(int w, int h, int depth, int type, const std::vector<std::vector<uint8_t>> &rows,
                         bool palette = false)
{
	std::vector<uint8_t> out = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
	std::vector<uint8_t> ihdr;
	be32(ihdr, uint32_t(w));
	be32(ihdr, uint32_t(h));
	ihdr.insert(ihdr.end(), { uint8_t(depth), uint8_t(type), 0, 0, 0 });
	chunk(out, "IHDR", ihdr);
	if (palette)
		chunk(out, "PLTE", { 0, 0, 0, 255, 255, 255, 1, 2, 3, 4, 5, 6 });
	std::vector<uint8_t> raw;
	for (const auto &r : rows) {
		raw.push_back(0);
		raw.insert(raw.end(), r.begin(), r.end());
	}
	std::vector<uint8_t> z = { 0x78, 0x01 };
	size_t p = 0;
	do {
		const size_t n = std::min<size_t>(65535, raw.size() - p);
		z.push_back(p + n == raw.size() ? 1 : 0);
		z.push_back(uint8_t(n));
		z.push_back(uint8_t(n >> 8));
		z.push_back(uint8_t(~n));
		z.push_back(uint8_t(~n >> 8));
		z.insert(z.end(), raw.begin() + long(p), raw.begin() + long(p + n));
		p += n;
	} while (p < raw.size());
	uint32_t a = 1, b = 0;
	for (uint8_t c : raw) {
		a = (a + c) % 65521;
		b = (b + a) % 65521;
	}
	be32(z, b << 16 | a);
	chunk(out, "IDAT", z);
	chunk(out, "IEND", {});
	return out;
}

std::vector<uint8_t> grey8(int w, int h, const std::vector<uint8_t> &v)
{
	std::vector<std::vector<uint8_t>> rows;
	for (int y = 0; y < h; ++y)
		rows.emplace_back(v.begin() + y * w, v.begin() + (y + 1) * w);
	return png(w, h, 8, 0, rows);
}

std::string tmpdir(const char *name)
{
	const auto d = std::filesystem::temp_directory_path() / name;
	std::filesystem::create_directories(d);
	return d.string();
}

void write_file(const std::string &path, const std::vector<uint8_t> &b)
{
	std::ofstream f(path, std::ios::binary);
	f.write(reinterpret_cast<const char *>(b.data()), std::streamsize(b.size()));
}

std::string key_hex(uint64_t k)
{
	char b[17];
	std::snprintf(b, sizeof b, "%016llx", (unsigned long long)k);
	return b;
}

} // namespace

TEST_SUITE(hires_png)
{
	Image img;
	std::string err;
	// 8-bit grey: values as stored.
	CHECK(parse_png(grey8(3, 2, { 0, 1, 2, 3, 2, 1 }), img, &err));
	CHECK_EQ(img.w, 3);
	CHECK_EQ(img.h, 2);
	CHECK_EQ(img.channels, 1);
	CHECK_EQ(int(img.px[3]), 3);
	CHECK_EQ(int(img.px[5]), 1);
	// 2-bit grey (4 pixels a byte, MSB first): stb scales to 0-255, we undo it.
	CHECK(parse_png(png(5, 1, 2, 0, { { 0x1b, 0xc0 } }), img, &err));  // 0 1 2 3 | 3
	CHECK_EQ(img.w, 5);
	CHECK_EQ(int(img.px[0]), 0);
	CHECK_EQ(int(img.px[1]), 1);
	CHECK_EQ(int(img.px[2]), 2);
	CHECK_EQ(int(img.px[3]), 3);
	CHECK_EQ(int(img.px[4]), 3);
	// RGB and RGBA -> 3 channels.
	CHECK(parse_png(png(1, 1, 8, 2, { { 0x10, 0x20, 0x30 } }), img, &err));
	CHECK_EQ(img.channels, 3);
	CHECK_EQ(int(img.px[2]), 0x30);
	CHECK(parse_png(png(2, 1, 8, 6, { { 1, 2, 3, 0, 4, 5, 6, 255 } }), img, &err));
	CHECK_EQ(img.channels, 3);
	CHECK_EQ(int(img.px[3]), 4);
	// Palette PNGs are refused (indices would be lost), so is a broken file.
	CHECK(!parse_png(png(1, 1, 8, 3, { { 0 } }, true), img, &err));
	auto bad = grey8(4, 4, std::vector<uint8_t>(16, 1));
	bad.resize(bad.size() - 30);
	CHECK(!parse_png(bad, img, &err));
	CHECK(!parse_png(std::vector<uint8_t>{ 'P', '5' }, img, &err));
}

TEST_SUITE(hires_pack_png)
{
	// The same one-tile pack with PGM and with PNG art gives the same tile.
	const std::string dir = tmpdir("cf2_hires_test_png");
	uint8_t tile[16];
	for (int i = 0; i < 16; ++i)
		tile[i] = uint8_t(i * 37 + 1);
	const std::string key = key_hex(cf2::gfx::tile_key(tile));
	std::vector<uint8_t> idx(16 * 16), rgb;
	for (int i = 0; i < 256; ++i) {
		idx[size_t(i)] = uint8_t((i * 7) % 4);
		rgb.insert(rgb.end(), { uint8_t(i), uint8_t(255 - i), uint8_t(i / 2) });
	}
	std::string pgm = "P5\n16 16\n3\n";
	pgm.append(idx.begin(), idx.end());
	write_file(dir + "/a.pgm", std::vector<uint8_t>(pgm.begin(), pgm.end()));
	write_file(dir + "/a.png", grey8(16, 16, idx));
	std::vector<std::vector<uint8_t>> rows;
	for (int y = 0; y < 16; ++y)
		rows.emplace_back(rgb.begin() + y * 48, rgb.begin() + (y + 1) * 48);
	write_file(dir + "/d.png", png(16, 16, 8, 2, rows));
	std::string ppm = "P6\n16 16\n255\n";
	ppm.append(rgb.begin(), rgb.end());
	write_file(dir + "/d.ppm", std::vector<uint8_t>(ppm.begin(), ppm.end()));
	HiTile got[2];
	int k = 0;
	for (const char *ext : { "pgm", "png" }) {
		const std::string det = std::string(ext) == "pgm" ? "d.ppm" : "d.png";
		const std::string json = "{\"format\":\"cf2-gfx/2\",\"items\":[{\"id\":\"t\",\"hires\":{\"scale\":2,\"image\":\"a." +
		                         std::string(ext) + "\",\"detail\":\"" + det +
		                         "\",\"palette\":[\"fff\",\"888\",\"0\"]},\"tiles\":[{\"key\":\"" + key +
		                         "\",\"solo\":true}]}]}";
		cf2::gfx::Pack pack;
		std::string err;
		CHECK(pack.parse(json, dir, &err));
		PackArt art;
		CHECK(art.load(pack, &err));
		std::vector<uint8_t> chars(0x2000, 0), map(0x1000, 0);
		std::memcpy(chars.data() + 5 * 16, tile, 16);
		art.update(chars.data(), map.data());
		const HiTile *t = art.slot_art(5, 2);
		CHECK(t != nullptr);
		if (t)
			got[k] = *t;
		++k;
	}
	CHECK(got[0].idx == got[1].idx);
	CHECK(got[0].detail == got[1].detail);
	CHECK(got[1].has_detail());
	CHECK_EQ(int(got[1].idx[7]), (7 * 7) % 4);
	CHECK_EQ(got[1].detail[1], uint32_t(1 << 16 | 254 << 8 | 0));
}

TEST_SUITE(hires_filter_odd)
{
	// EPX at every scale is symmetric: filtering a mirrored or transposed tile gives
	// the mirrored / transposed result. At N = 5 and 7 the 6x / 8x cascades used to
	// be resampled from the left/top edge, which broke this (the right and bottom
	// corners lost a row); sampling pixel centres keeps it.
	uint32_t s = 12345;
	auto rnd = [&s] {
		s = s * 1664525u + 1013904223u;
		return s >> 8;
	};
	for (int trial = 0; trial < 40; ++trial) {
		uint8_t g[kGrid * kGrid], gh[kGrid * kGrid], gt[kGrid * kGrid];
		for (int i = 0; i < kGrid * kGrid; ++i)
			g[i] = uint8_t(rnd() % (trial < 20 ? 3 : 8));  // later trials: transparent and other-palette rings
		for (int y = 0; y < kGrid; ++y)
			for (int x = 0; x < kGrid; ++x) {
				gh[y * kGrid + x] = g[y * kGrid + (kGrid - 1 - x)];
				gt[y * kGrid + x] = g[x * kGrid + y];
			}
		for (int n = 2; n <= 8; ++n) {
			HiTile a, h, t;
			filter_tile(Filter::Epx, g, n, a);
			filter_tile(Filter::Epx, gh, n, h);
			filter_tile(Filter::Epx, gt, n, t);
			const int ts = 8 * n;
			int bad_h = 0, bad_t = 0;
			for (int y = 0; y < ts; ++y)
				for (int x = 0; x < ts; ++x) {
					bad_h += a.idx[size_t(y * ts + x)] != h.idx[size_t(y * ts + (ts - 1 - x))];
					bad_t += a.idx[size_t(y * ts + x)] != t.idx[size_t(x * ts + y)];
				}
			if (bad_h || bad_t)
				std::fprintf(stderr, "trial %d n %d: %d mirrored, %d transposed pixels differ\n", trial, n, bad_h, bad_t);
			CHECK_EQ(bad_h, 0);
			CHECK_EQ(bad_t, 0);
		}
	}
}

namespace {

// Plane 1 (front) all slot 2 (solid index 1, colour P), plane 2 transparent, back
// colour Bk, sprites 0 and 1 solid S (slot 1) at (40, 40) and (48, 48): an L-shaped
// pair whose inner corner touches plane pixels.
constexpr uint16_t kP = 0x0f00, kS = 0x00f0, kBk = 0x000f;

void edge_screen(K2GE &k)
{
	k.reset();
	k.vram[0x002] = k.vram[0x003] = 0;
	k.vram[0x004] = 160;
	k.vram[0x005] = 152;
	k.vram[0x012] = 0;
	k.vram[0x020] = k.vram[0x021] = 0;
	k.vram[0x030] = 0;
	for (int i = 0x032; i <= 0x035; ++i)
		k.vram[size_t(i)] = 0;
	k.vram[0x118] = 0x80;  // back colour index 0
	auto w16 = [&](int a, uint16_t v) {
		k.vram[size_t(a)] = uint8_t(v);
		k.vram[size_t(a + 1)] = uint8_t(v >> 8);
	};
	w16(0x3e0, kBk);
	w16(0x280 + 2, kP);  // plane 1 palette 0, colour 1
	w16(0x200 + 2, kS);  // sprite palette 0, colour 1
	for (int b = 0; b < 16; ++b) {
		k.vram[size_t(0x2000 + 16 + b)] = 0x55;  // slot 1
		k.vram[size_t(0x2000 + 32 + b)] = 0x55;  // slot 2
	}
	for (int c = 0; c < 1024; ++c) {
		w16(0x1000 + c * 2, 2);
		w16(0x1800 + c * 2, 0);
	}
	for (int i = 0; i < 64; ++i)
		w16(0x800 + i * 4, 0);
	for (int i = 0; i < 2; ++i) {
		w16(0x800 + i * 4, uint16_t(3 << 11 | 1));
		k.vram[size_t(0x802 + i * 4)] = uint8_t(40 + 8 * i);
		k.vram[size_t(0x803 + i * 4)] = uint8_t(40 + 8 * i);
		k.vram[size_t(0xC00 + i)] = 0;
	}
}

} // namespace

TEST_SUITE(hires_edges)
{
	K2GE k;
	edge_screen(k);
	FrameRecord rec;
	rec.record_static(k);
	const int n = 4, W = 160 * n, H = 152 * n;
	const uint32_t P = ngpc::rgb12_to_rgb24(kP), S = ngpc::rgb12_to_rgb24(kS);
	std::vector<uint32_t> off(size_t(W * H)), on(off.size()), ne(off.size()), nn(off.size());
	Renderer r;
	r.set_scale(n);
	r.set_filter(Filter::Epx);
	r.render(rec, off.data(), W);
	r.set_edges(true);
	r.render(rec, on.data(), W);
	auto at = [&](const std::vector<uint32_t> &v, int x, int y) { return v[size_t(y * W + x)]; };
	// Plane pixel (48, 47): left (47, 47) and below (48, 48) are sprite pixels: its
	// bottom-left corner (3 hi-res pixels at N = 4) takes the sprite colour.
	CHECK_EQ(at(off, 48 * n, 47 * n + 3), P);
	CHECK_EQ(at(on, 48 * n, 47 * n + 3), S);
	CHECK_EQ(at(on, 48 * n + 1, 47 * n + 3), S);
	CHECK_EQ(at(on, 48 * n, 47 * n + 2), S);
	CHECK_EQ(at(on, 48 * n + 2, 47 * n + 3), P);
	CHECK_EQ(at(on, 48 * n + 1, 47 * n + 2), P);
	CHECK(r.stats().edge_corners > 0);
	// The same for plane pixel (47, 48) (top right corner).
	CHECK_EQ(at(on, 47 * n + 3, 48 * n), S);
	// Far from the sprites nothing changes; inside one layer nothing changes.
	int changed = 0;
	for (int y = 0; y < H; ++y)
		for (int x = 0; x < W; ++x)
			if (off[size_t(y * W + x)] != on[size_t(y * W + x)]) {
				++changed;
				CHECK(x >= 38 * n && x < 58 * n && y >= 38 * n && y < 58 * n);
			}
	CHECK(changed > 0);
	// Nearest filter: the pass is off, the frame is exact.
	Renderer q;
	q.set_scale(n);
	q.render(rec, nn.data(), W);
	q.set_edges(true);
	q.render(rec, ne.data(), W);
	CHECK(nn == ne);
	CHECK_EQ(q.stats().edge_corners, uint64_t(0));
}
