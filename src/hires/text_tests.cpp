// SPDX-License-Identifier: MIT
// ROM-free tests of the hi-res text layer (docs/upscale.md, "Hi-res text"):
// draw records, the hook in the text engine, the hi-res font format, the glyph
// rasteriser, the layer's tile rule and the stub compositor's exactness.
#include "test.h"

#include "game/l10n.h"
#include "game/text_render.h"
#include "hires/text_font.h"
#include "hires/text_layer.h"
#include "hires/text_records.h"
#include "hires/text_stub.h"
#include "ngpc/k2ge.h"
#ifdef CF2_HIRES_CORE
#include "hires/record.h"
#include "hires/render.h"
#include "hires/text_art.h"
#endif

#include <cstring>
#include <random>
#include <string>
#include <vector>

using namespace cf2;
using namespace cf2::game;
namespace ht = cf2::hires::text;

namespace {

// A 2 MiB cartridge image of zeros with the tables the language loader reads.
struct SynthRom {
	std::vector<uint8_t> rom = std::vector<uint8_t>(0x200000, 0);
	void put32(uint32_t off, uint32_t v)
	{
		for (int i = 0; i < 4; ++i)
			rom[off + uint32_t(i)] = uint8_t(v >> (8 * i));
	}
	void put(uint32_t off, const std::vector<uint8_t> &b) { std::memcpy(&rom[off], b.data(), b.size()); }
	SynthRom()
	{
		for (uint32_t i = 0; i < 6250; ++i)
			put32(0x0E0000 + 4 * i, 0xFFFFFFFF);
		put32(0x0E0000 + 4 * 0, 0x2E6200);  // text 0
		put(0x0E6200, { 0x41, 0x42, 0x00 });
		put32(0x0E0000 + 4 * 1, 0x2E6210);  // text 1
		put(0x0E6210, { 0x41, 0x00 });
		for (uint32_t n = 0; n < 425; ++n)
			put32(0x080000 + 4 * n, 0x2806A4 + 0x40 * n);
	}
};

class FlatBus final : public Bus {
public:
	explicit FlatBus(const std::vector<uint8_t> &rom) : m_rom(rom), ram(0x8000, 0) {}
	const std::vector<uint8_t> *overlay = nullptr;
	std::vector<uint8_t> ram;  // 0x4000-0xBFFF (work RAM and VRAM)
	uint8_t read8(uint32_t a) override
	{
		a &= 0xFFFFFF;
		if (a >= 0x4000 && a < 0xC000)
			return ram[a - 0x4000];
		if (a >= 0x200000 && a < 0x200000 + m_rom.size())
			return m_rom[a - 0x200000];
		if (overlay && a >= l10n::kOverlayBase && a < l10n::kOverlayBase + overlay->size())
			return (*overlay)[a - l10n::kOverlayBase];
		return 0xFF;
	}
	void write8(uint32_t a, uint8_t v) override
	{
		a &= 0xFFFFFF;
		if (a >= 0x4000 && a < 0xC000)
			ram[a - 0x4000] = v;
	}
	const uint8_t *tile(uint16_t t) const { return &ram[text::tile_address(t) - 0x4000]; }

private:
	const std::vector<uint8_t> &m_rom;
};

font::Chain mono8()
{
	font::Font f;
	std::string err;
	const bool ok = f.load_hex8(std::string(CF2_SOURCE_DIR) + "/third_party/cf2mono8/cf2mono8.hex8", &err);
	CHECK(ok);
	font::Chain c;
	c.add(f);
	return c;
}

l10n::Json doc_of(const std::string &strings)
{
	l10n::Json d;
	std::string err;
	CHECK(l10n::parse_json("{\"format\": \"cf2-l10n/1\", \"language\": \"xx\", \"name\": \"Test\", \"strings\": {" + strings + "}}",
	                       d, &err));
	return d;
}

// A scale-2 test font: 'A' is a 4x4 box outline at rows 2-5, advance 6.
const char *kTestHi = "# name: test\n# scale: 2\n0041:6:0:2:4:F09090F0\n0020:5:0:0:0:\n";

ht::HiFont test_hi()
{
	ht::HiFont f;
	std::string err;
	CHECK(f.parse(kTestHi, &err));
	return f;
}

ht::TileBytes bytes_of(const uint8_t *p)
{
	ht::TileBytes b{};
	std::memcpy(b.data(), p, 16);
	return b;
}

} // namespace

TEST_SUITE(hires_text_records)
{
	ht::Records r;
	ht::TileBytes a{}, b{};
	a[0] = 0x55;
	b[0] = 0xAA;
	auto run = r.begin_run(1, 3);
	run->glyphs.push_back({ U'A', 0, 4, 0, 3 });
	r.cell(run, 10, a);
	r.cell(run, 11, b);
	ht::Hit h;
	CHECK(r.find(10, a.data(), h) && h.run == run.get() && h.cell == 0);
	CHECK(r.find(11, b.data(), h) && h.cell == 1);
	CHECK(!r.find(11, a.data(), h));  // the tile changed since: not text
	CHECK(!r.find(12, a.data(), h));
	CHECK_EQ(r.frame_runs().size(), size_t(1));
	r.start_frame();
	CHECK_EQ(r.frame_runs().size(), size_t(0));
	CHECK(r.find(10, a.data(), h));  // tiles outlive the frame list
	auto run2 = r.begin_run(0, 2);
	r.cell(run2, 10, b);  // a newer run takes the tile
	CHECK(r.find(10, b.data(), h) && h.run == run2.get());
	CHECK(r.find(10, a.data(), h) && h.run == run.get());  // lines still showing the old bytes
	ht::TileBytes c{};
	c[0] = 0x0F;
	auto run3 = r.begin_run(1, 3);
	r.cell(run3, 10, c);  // only the last two writes are kept
	CHECK(!r.find(10, a.data(), h));
	r.forget(11);
	CHECK(r.find(11, b.data(), h));  // forget() keeps the write as the previous one
	r.forget(11);
	CHECK(r.find(11, b.data(), h));
	r.cell(run3, 11, c);
	r.forget(11);
	CHECK(!r.find(11, b.data(), h) && r.find(11, c.data(), h));
	CHECK_EQ(r.runs_recorded(), uint64_t(3));
	// recoloured() matches text::draw_tile
	SynthRom s;
	FlatBus bus(s.rom);
	font::Tile t = font::render_cell(nullptr, nullptr);
	t[3] = 0xFF;  // some ink (3) pixels
	for (const text::Colours c : { text::Colours{ 1, 3 }, text::Colours{ 0, 2 }, text::Colours{ 2, 1 } }) {
		text::draw_tile(bus, text::tile_address(40), t, c);
		CHECK(ht::recoloured(t, c.paper, c.ink) == bytes_of(bus.tile(40)));
	}
}

TEST_SUITE(hires_text_hook)
{
	SynthRom s;
	const font::Chain f = mono8();
	l10n::Language lang;
	std::string err;
	CHECK(lang.build(doc_of(R"("text.0": "BA\uac00 Hi", "text.1": "\uac00{name:player}\ub098")"), f, s.rom, &err));
	auto run_text = [&](bool records, uint32_t src, std::vector<uint8_t> &ram_out, int &charged) {
		FlatBus bus(s.rom);
		bus.overlay = &lang.overlay();
		bus.write8(text::kPlayerName, 0x43);  // a name in the ROM's glyphs (no translated ROM string has these bytes)
		bus.write8(text::kPlayerName + 1, 0x00);
		ht::records().clear();
		ht::records().on = records;
		l10n::set_active(&lang);
		text::TextArea area;
		area.dest = text::tile_address(10);
		area.capacity = 18;
		area.row_width = 18;
		text::draw_text(bus, src, area);
		l10n::set_active(nullptr);
		ht::records().on = false;
		ram_out = bus.ram;
		charged = bus.charged();
		return bus.ram;
	};
	std::vector<uint8_t> with, without;
	int c_with = 0, c_without = 0;
	run_text(true, 0x2E6200, with, c_with);
	// one run: B A 가 (space) H i -> 4 tiles from tile 10
	CHECK_EQ(ht::records().frame_runs().size(), size_t(1));
	const ht::Run &r = *ht::records().frame_runs()[0];
	CHECK(r.paper == 1 && r.ink == 3);
	CHECK(r.tiles == std::vector<uint16_t>({ 10, 11, 12, 13 }));
	CHECK_EQ(r.glyphs.size(), size_t(5));
	const char32_t cps[5] = { U'B', U'A', 0xAC00, U'H', U'i' };
	const int xs[5] = { 0, 4, 8, 20, 24 };
	for (size_t k = 0; k < 5 && k < r.glyphs.size(); ++k) {
		CHECK(r.glyphs[k].cp == cps[k]);
		CHECK_EQ(int(r.glyphs[k].x), xs[k]);
	}
	ht::Hit h;
	for (uint16_t t = 10; t < 14; ++t)
		CHECK(ht::records().find(t, &with[text::tile_address(t) - 0x4000], h) && h.cell == t - 10);
	// records never change what is drawn, RAM or the time charged
	run_text(false, 0x2E6200, without, c_without);
	CHECK(with == without);
	CHECK_EQ(c_with, c_without);
	CHECK_EQ(ht::records().runs_recorded(), uint64_t(0));

	// an insert drawn in the ROM's glyphs splits the text into two runs and is not text
	run_text(true, 0x2E6210, with, c_with);
	const auto &runs = ht::records().frame_runs();
	std::vector<const ht::Run *> used;
	for (const auto &p : runs)
		if (!p->tiles.empty())
			used.push_back(p.get());
	CHECK_EQ(used.size(), size_t(2));
	if (used.size() != 2)
		for (const ht::Run *u : used) {
			std::fprintf(stderr, "run %llu:", (unsigned long long)u->serial);
			for (uint16_t t : u->tiles)
				std::fprintf(stderr, " t%u", t);
			for (const auto &g : u->glyphs)
				std::fprintf(stderr, " U+%04X@%d", unsigned(g.cp), g.x);
			std::fprintf(stderr, "\n");
		}
	if (used.size() == 2) {
		CHECK(used[0]->tiles == std::vector<uint16_t>({ 10 }));
		CHECK(used[1]->tiles == std::vector<uint16_t>({ 12 }));
		CHECK(used[1]->glyphs.size() == 1 && used[1]->glyphs[0].cp == 0xB098 && used[1]->glyphs[0].x == 0);
	}
	CHECK(!ht::records().find(11, &with[text::tile_address(11) - 0x4000], h));
	run_text(false, 0x2E6210, without, c_without);
	CHECK(with == without);
	CHECK_EQ(c_with, c_without);

	// a language's character code met outside the overlay (draw_glyph, hook 3): one
	// character alone in its tile; a ROM glyph drawn there afterwards is not text
	{
		FlatBus bus(s.rom);
		ht::records().clear();
		ht::records().on = true;
		l10n::set_active(&lang);
		const uint16_t code = 0x300;  // the language's first character
		const char32_t cp = lang.char_of_glyph(code);
		text::draw_glyph(bus, text::tile_address(30), code, text::Colours{ 0, 2 });
		ht::Hit h2;
		CHECK(cp != 0);
		CHECK(ht::records().find(30, bus.tile(30), h2) && h2.run->glyphs.size() == 1 && h2.run->glyphs[0].cp == cp &&
		      h2.run->glyphs[0].x == 0 && h2.run->paper == 0 && h2.run->ink == 2);
		text::draw_glyph(bus, text::tile_address(30), 0x41, text::Colours{ 1, 3 });
		CHECK(!ht::records().find(30, bus.tile(30), h2));
		l10n::set_active(nullptr);
		ht::records().on = false;
	}
	{
		FlatBus bus(s.rom);
		ht::records().clear();
		ht::records().on = true;
		text::TextArea area;
		area.dest = text::tile_address(10);
		area.capacity = 18;
		area.row_width = 18;
		text::draw_text(bus, 0x2E6200, area);
		ht::records().on = false;
		CHECK_EQ(ht::records().runs_recorded(), uint64_t(0));
	}
	ht::records().clear();
}

TEST_SUITE(hires_text_font)
{
	ht::HiFont f = test_hi();
	CHECK_EQ(f.scale(), 2);
	CHECK(f.name() == "test");
	const ht::HiGlyph *a = f.find(U'A');
	CHECK(a && a->advance == 6 && a->top == 2 && a->width == 4 && a->rows.size() == 4);
	if (a) {
		CHECK(a->ink(0, 0) && a->ink(3, 0) && !a->ink(1, 1) && a->ink(3, 3) && !a->ink(4, 0));
	}
	const ht::HiGlyph *sp = f.find(U' ');
	CHECK(sp && sp->advance == 5 && sp->rows.empty());
	// errors
	std::string err;
	ht::HiFont bad;
	CHECK(!bad.parse("0041:6:0:2:4:F09\n", &err));       // half a row
	CHECK(!bad.parse("0041:6:0:15:4:F0F0\n", &err));     // taller than the 16-row cell
	CHECK(!bad.parse("# scale: 9\n", &err));
	CHECK(!bad.parse("0041:6:0:2\n", &err));
	// a 32-column glyph (8 hex digits per row) keeps every bit
	ht::HiFont wide;
	CHECK(wide.parse("# scale: 4\n0057:32:0:0:32:80000001\n", &err));
	CHECK(wide.find(U'W') && wide.find(U'W')->ink(0, 0) && wide.find(U'W')->ink(31, 0) && !wide.find(U'W')->ink(30, 0));
	// the committed default font
	ht::HiFont d;
	CHECK(d.load(std::string(CF2_SOURCE_DIR) + "/third_party/cf2hi16/cf2hi16.hexhi", &err));
	CHECK_EQ(d.scale(), 2);
	CHECK(d.name() == "CF2 Hi 16");
	CHECK(d.find(0xAC00) && d.find(0xD7A3) && d.find(U'g') && d.find(0x0416));
	CHECK(d.size() > 12000);
	// load_pack: absent key -> the default font; [] -> none; a missing name -> error
	ht::Layer l;
	CHECK(l.load_pack(std::string(CF2_SOURCE_DIR) + "/lang/sample-ko.json", &err));
	CHECK(l.fonts().size() == 1 && l.fonts()[0].name() == "CF2 Hi 16");
	std::string tried;
	CHECK(ht::Layer::find_font(std::string(CF2_SOURCE_DIR) + "/lang/x.json", "nosuch", &tried).empty());
}

TEST_SUITE(hires_text_raster)
{
	// scale_mask: nearest for 3, Scale2x (EPX) for 2
	const std::vector<uint8_t> diag = { 1, 0, 0, 1 };
	const std::vector<uint8_t> n3 = ht::scale_mask(diag, 2, 2, 3);
	CHECK(n3.size() == 36 && n3[0] && n3[2] && !n3[3] && n3[35]);
	const std::vector<uint8_t> e2 = ht::scale_mask(diag, 2, 2, 2);
	CHECK(e2.size() == 16);
	CHECK(e2[0] && e2[1] && e2[4] && e2[5]);  // the ink pixel stays a full block
	CHECK(e2[1 * 4 + 2] && !e2[0 * 4 + 2]);    // the diagonal gap is filled on its inner side
	CHECK(e2[2 * 4 + 1] && !e2[3 * 4 + 1]);
	CHECK_EQ(ht::scale_mask(diag, 2, 2, 4).size(), size_t(64));

	ht::Layer l;
	l.add_font(test_hi());
	font::Font nf;
	std::string err;
	CHECK(nf.parse_hex8("0041:4:F0909090F0000000\n0042:4:F0F0F0F0F0F0F0F0\n", &err));
	font::Chain chain;
	chain.add(nf);
	l.set_native(&chain);
	// 'A' at x 6 (native advance 4): straddles cells 0 and 1
	ht::Run run;
	run.paper = 1;
	run.ink = 3;
	run.tiles = { 5, 6 };
	run.glyphs.push_back({ U'A', 6, 4, 0, 4 });
	std::vector<uint8_t> o(32 * 32);
	// N = 2: hi-res box 8 px, glyph advance 6 -> 1 px in: columns 13-16, rows 2-5
	l.draw_cell(run, 0, 2, o.data());
	CHECK(o[2 * 16 + 13] == 3 && o[2 * 16 + 15] == 3 && o[2 * 16 + 12] == 1 && o[0] == 1);
	CHECK(o[3 * 16 + 13] == 3 && o[3 * 16 + 14] == 1 && o[1 * 16 + 13] == 1 && o[6 * 16 + 13] == 1);
	l.draw_cell(run, 1, 2, o.data());
	CHECK(o[2 * 16 + 0] == 3 && o[2 * 16 + 1] == 1 && o[3 * 16 + 0] == 3);
	// N = 4 with the scale-2 font at 2x: columns 26-33, rows 4-11
	l.draw_cell(run, 0, 4, o.data());
	CHECK(o[4 * 32 + 26] == 3 && o[4 * 32 + 25] == 1 && o[11 * 32 + 27] == 3 && o[12 * 32 + 27] == 1 && o[3 * 32 + 27] == 1);
	CHECK(o[6 * 32 + 26] == 3 && o[6 * 32 + 28] == 1);  // the outline's inside stays paper
	l.draw_cell(run, 1, 4, o.data());
	CHECK(o[4 * 32 + 1] == 3 && o[4 * 32 + 2] == 1);
	// N = 3: no font divides 3 -> the native glyph, nearest: columns 18-29 (cell 0: 18-23)
	l.draw_cell(run, 0, 3, o.data());
	CHECK(o[0 * 24 + 18] == 3 && o[2 * 24 + 23] == 3 && o[0 * 24 + 17] == 1 && o[3 * 24 + 21] == 1 && o[3 * 24 + 18] == 3);
	l.draw_cell(run, 1, 3, o.data());
	CHECK(o[0 * 24 + 5] == 3 && o[0 * 24 + 6] == 1);
	// a glyph no font has at all draws nothing; ink colour follows the run
	run.glyphs = { { U'Z', 0, 4, 0, 4 } };
	run.ink = 2;
	run.paper = 0;
	l.draw_cell(run, 0, 2, o.data());
	bool all_paper = true;
	for (int i = 0; i < 256; ++i)
		all_paper &= o[size_t(i)] == 0;
	CHECK(all_paper);
	// 'B' has no hi-res glyph: drawn from the native glyph by Scale2x (a 4x8 block: its corners round off)
	run.glyphs = { { U'B', 0, 4, 0, 4 } };
	l.draw_cell(run, 0, 2, o.data());
	CHECK(o[0] == 0 && o[1] == 2 && o[16] == 2 && o[15 * 16 + 7] == 0 && o[14 * 16 + 7] == 2 && o[15 * 16 + 6] == 2 && o[8] == 0);
}

TEST_SUITE(hires_text_layer)
{
	ht::Layer l;
	l.add_font(test_hi());
	ht::records().clear();
	ht::TileBytes ink = ht::recoloured(font::render_cell(nullptr, nullptr), 1, 3), paper = ink;
	ink[0] = 0xFF;  // pixels 4-7 of row 0 are ink (3)
	auto run = ht::records().begin_run(1, 3);
	run->glyphs.push_back({ U'A', 0, 4, 0, 4 });
	ht::records().cell(run, 20, ink);
	ht::records().cell(run, 21, paper);
	std::vector<uint8_t> o(16 * 16);
	CHECK(l.tile(20, ink.data(), 2, o.data()));
	CHECK(o[2 * 16 + 1] == 3);  // 'A' (advance 6 in a box of 8: 1 px in)
	CHECK(!l.tile(21, paper.data(), 2, o.data()));  // paper only: left to the filter
	CHECK(!l.tile(20, paper.data(), 2, o.data()));  // bytes changed: not text
	CHECK(!l.tile(22, ink.data(), 2, o.data()));    // never text
	CHECK(!l.tile(20, ink.data(), 1, o.data()));    // scale 1: the native tile
	l.enabled = false;
	CHECK(!l.tile(20, ink.data(), 2, o.data()));
	ht::records().clear();
}

namespace {

// Every tile nearest-neighbour, through the TileSource path (flips applied by the compositor).
struct NearestSource : ht::TileSource {
	bool tile(uint16_t, const uint8_t *b, int n, uint8_t *out) const override
	{
		for (int y = 0; y < 8 * n; ++y) {
			const uint16_t bits = uint16_t(b[2 * (y / n)] | b[2 * (y / n) + 1] << 8);
			for (int x = 0; x < 8 * n; ++x)
				out[y * 8 * n + x] = uint8_t(ngpc::K2GE::row_pixel(bits, x / n, false));
		}
		return true;
	}
};

void random_vram(ngpc::K2GE &k, std::mt19937 &rng, bool compat)
{
	for (auto &b : k.vram)
		b = uint8_t(rng());
	k.vram[0x002] = uint8_t(rng() % 40);
	k.vram[0x003] = uint8_t(rng() % 40);
	k.vram[0x004] = uint8_t(100 + rng() % 100);
	k.vram[0x005] = uint8_t(100 + rng() % 100);
	k.vram[0x012] &= 0x87;
	k.vram[0x7E2] = compat ? 0x80 : 0x00;
}

} // namespace

TEST_SUITE(hires_text_stub)
{
	std::mt19937 rng(7);
	NearestSource ns;
	for (int trial = 0; trial < 6; ++trial) {
		ngpc::K2GE k;
		random_vram(k, rng, trial == 5);
		ht::StubRenderer stub;
		stub.capture = true;
		k.render_hook = &stub;
		std::vector<uint32_t> native(ngpc::kScreenW * ngpc::kScreenH);
		std::vector<uint16_t> line(ngpc::kScreenW);
		for (int y = 0; y < ngpc::kScreenH; ++y) {
			if (y == 76)  // a mid-frame change: scroll and a palette entry
				k.vram[0x032] = uint8_t(k.vram[0x032] + 3), k.vram[0x290] ^= 0x0F;
			k.render_line(y, line.data());
			for (int x = 0; x < ngpc::kScreenW; ++x)
				native[size_t(y * ngpc::kScreenW + x)] = ngpc::rgb12_to_rgb24(line[size_t(x)]);
		}
		k.render_hook = nullptr;
		for (int n : { 1, 2, 3 }) {
			const std::vector<uint32_t> want = ht::nearest(native.data(), n);
			std::vector<uint32_t> got, via;
			stub.compose(n, nullptr, got);
			stub.compose(n, &ns, via);
			long d1 = 0, d2 = 0;
			for (size_t i = 0; i < want.size(); ++i) {
				d1 += got[i] != want[i];
				d2 += via[i] != want[i];
			}
			if (d1 || d2)
				std::fprintf(stderr, "stub trial %d x%d: %ld / %ld differing pixels\n", trial, n, d1, d2);
			CHECK_EQ(d1, 0L);
			CHECK_EQ(d2, 0L);
		}
	}
#ifdef CF2_HIRES_CORE
	// The text layer through the renderer core (TextArt) gives the same frame as the stub.
	{
		ngpc::K2GE k;
		random_vram(k, rng, false);
		ht::records().clear();
		ht::Layer l;
		l.add_font(test_hi());
		ht::TileBytes ink = ht::recoloured(font::render_cell(nullptr, nullptr), 1, 3);
		ink[0] = 0xFF;
		auto run = ht::records().begin_run(1, 3);
		run->glyphs.push_back({ U'A', 2, 4, 0, 4 });
		for (int t = 0; t < 512; t += 3) {  // every third slot is "text"
			std::memcpy(&k.vram[0x2000 + 16 * t], ink.data(), 16);
			ht::records().cell(run, uint16_t(t), ink);
		}
		ht::StubRenderer stub;
		stub.capture = true;
		k.render_hook = &stub;
		cf2::hires::FrameRecord rec;
		k.line_tap = &rec;
		std::vector<uint16_t> line(ngpc::kScreenW);
		for (int y = 0; y < ngpc::kScreenH; ++y)
			k.render_line(y, line.data());
		k.render_hook = nullptr;
		k.line_tap = nullptr;
		ht::TextArt art(l);
		cf2::hires::Renderer core;
		core.add_provider(&art);
		for (int n : { 2, 4 }) {
			core.set_scale(n);
			std::vector<uint32_t> a(size_t(160 * n * 152 * n)), b;
			core.render(rec, a.data(), 160 * n);
			ht::StubRenderer::Stats st;
			stub.compose(n, &l, b, &st);
			long d = 0;
			for (size_t i = 0; i < a.size(); ++i)
				d += a[i] != b[i];
			if (d)
				std::fprintf(stderr, "core vs stub x%d: %ld differing pixels\n", n, d);
			CHECK_EQ(d, 0L);
			CHECK(st.text_tiles > 0 && art.served() > 0);
		}
		ht::records().clear();
	}
#endif
}
