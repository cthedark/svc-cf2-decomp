// SPDX-License-Identifier: MIT
// ROM-free tests of the translation loader: JSON reader, tag parser, font,
// layout/encoding (shared cases with tools/l10n/test_l10n.py), the language
// overlay on a synthetic cartridge, and the text hooks.
//   cf2-l10n-tests [suite]   (suites: json, tags, font, layout, loader, hooks)
#include "../../../tests/test.h"

#include "game/font.h"
#include "game/l10n.h"
#include "game/l10n_json.h"
#include "game/l10n_tags.h"
#include "game/text.h"
#include "game/text_render.h"

#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace cf2::game;
using namespace cf2::game::l10n;

namespace {

std::string slurp(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	std::stringstream ss;
	ss << f.rdbuf();
	return ss.str();
}

std::string testdata(const char *name) { return std::string(CF2_L10N_TESTDATA) + "/" + name; }

std::vector<uint8_t> unhex(const std::string &h)
{
	std::vector<uint8_t> out;
	for (size_t i = 0; i + 1 < h.size(); i += 2)
		out.push_back(uint8_t(std::stoul(h.substr(i, 2), nullptr, 16)));
	return out;
}

font::Font test_font()
{
	font::Font f;
	std::string err;
	const bool ok = f.load_hex8(testdata("test.hex8"), &err);
	CHECK(ok);
	if (!ok)
		std::fprintf(stderr, "%s\n", err.c_str());
	return f;
}

// A 2 MiB cartridge image of zeros with just the tables the loader reads.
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
		put32(0x0E0000 + 4 * 0, 0x2E6200);  // text 0: "AB"
		put(0x0E6200, { 0x41, 0x42, 0x00 });
		put32(0x0E0000 + 4 * 7, 0x2E6210);  // text 7: a menu with two items
		put(0x0E6210, { 0x0E, 0x02, 0x00, 0x01, 0x0B, 1, 0, 0, 1, 0, 0, 0x60, 0x0B, 5, 0, 1, 0, 0, 0, 0x61, 0x62, 0x0B, 0x00 });
		for (uint32_t n = 0; n < 425; ++n)
			put32(0x080000 + 4 * n, 0x2806A4 + 0x40 * n);
		put32(0x0E0000 + 4 * 9, 0x2E6230);  // text 9: "A"
		put(0x0E6230, { 0x41, 0x00 });
		put(0x0806A4 + 0x40 * 3, { 0xB0, 0xB1, 0x00 });  // card 3's name
	}
};

class FlatBus final : public Bus {
public:
	explicit FlatBus(const std::vector<uint8_t> &rom) : m_rom(rom), m_ram(0x8000, 0) {}
	const std::vector<uint8_t> *overlay = nullptr;
	uint8_t read8(uint32_t a) override
	{
		a &= 0xFFFFFF;
		if (a >= 0x4000 && a < 0xC000)
			return m_ram[a - 0x4000];
		if (a >= 0x200000 && a < 0x200000 + m_rom.size())
			return m_rom[a - 0x200000];
		if (overlay && a >= kOverlayBase && a < kOverlayBase + overlay->size())
			return (*overlay)[a - kOverlayBase];
		return 0xFF;
	}
	void write8(uint32_t a, uint8_t v) override
	{
		a &= 0xFFFFFF;
		if (a >= 0x4000 && a < 0xC000)
			m_ram[a - 0x4000] = v;
	}

private:
	const std::vector<uint8_t> &m_rom;
	std::vector<uint8_t> m_ram;
};

} // namespace

TEST_SUITE(json)
{
	Json j;
	std::string err;
	CHECK(parse_json(R"({"a": [1, -2.5, true, false, null], "s": "x\"\\\/\n\u00e9\ud83d\ude00", "o": {}})", j, &err));
	CHECK(j.type == Json::Object);
	const Json *a = j.get("a");
	CHECK(a && a->type == Json::Array && a->array.size() == 5);
	if (a && a->array.size() == 5) {
		CHECK(a->array[1].number == -2.5);
		CHECK(a->array[2].boolean);
		CHECK(a->array[4].type == Json::Null);
	}
	CHECK(j.get_string("s") == "x\"\\/\n\xC3\xA9\xF0\x9F\x98\x80");
	CHECK(j.get("o") && j.get("o")->object.empty());
	CHECK(!parse_json("{\"a\": 1,\n \"b\" 2}", j, &err));
	CHECK(err.find("line 2") != std::string::npos);
	CHECK(!parse_json("[1, 2", j, &err));
	CHECK(!parse_json("\"\\ud800\"", j, &err));  // unpaired surrogate
	CHECK(!parse_json("{} x", j, &err));
	CHECK(utf8_to_u32("A\xED\x95\x9C") == std::u32string(U"A\uD55C"));
}

TEST_SUITE(tags)
{
	std::vector<Token> t;
	std::string err;
	CHECK(parse_tags("{speaker:3}Hi {name:player}!{br}{{x}}{yesno:no}", t, &err));
	CHECK(t.size() == 7);
	if (t.size() == 7) {
		CHECK(t[0].kind == Tok::Speaker && t[0].value == 3);
		CHECK(t[1].kind == Tok::Text && t[1].text == U"Hi ");
		CHECK(t[2].kind == Tok::Insert && t[2].value == 0x10);
		CHECK(t[4].kind == Tok::Br);
		CHECK(t[5].kind == Tok::Text && t[5].text == U"{x}");
		CHECK(t[6].kind == Tok::YesNo && t[6].value == 1);
	}
	CHECK(parse_tags("{menu:3,1,17}{item:4,2,0,0,0,1}A", t, &err));
	CHECK(t.size() == 3 && t[0].kind == Tok::Menu && t[0].v[2] == 17 && t[1].v[0] == 4 && t[1].v[5] == 1);
	CHECK(parse_tags("{g:HP}{g:0x1E5}{g:sp0}", t, &err));
	CHECK(t.size() == 3 && t[0].value == 0x1EF && t[1].value == 0x1E5 && t[2].value == 0x20);
	CHECK(parse_tags("{card:name}{card:ability}{text:id}{num:24}{code:1A}", t, &err));
	CHECK(t.size() == 5 && t[0].value == 0x12 && t[1].value == 0x13 && t[2].value == 0x15 && t[3].value == 0x19 &&
	      t[4].kind == Tok::Code && t[4].value == 0x1A);
	CHECK(glyph_by_name("star2") == 0x1E8 && glyph_by_name("nosuch") == -1);

	const Json doc = [] {
		Json d;
		std::string e;
		parse_json(slurp(testdata("layout_vectors.json")), d, &e);
		return d;
	}();
	const Json *errors = doc.get("errors");
	CHECK(errors && !errors->array.empty());
	if (errors)
		for (const Json &c : errors->array) {
			const bool ok = parse_tags(c.get_string("text"), t, &err);
			if (ok)
				std::fprintf(stderr, "tags: '%s' should fail (%s)\n", c.get_string("text").c_str(),
				             c.get_string("why").c_str());
			CHECK(!ok);
		}
}

TEST_SUITE(font)
{
	font::Font f = test_font();
	CHECK(f.name().find("test font") != std::string::npos);
	const font::Glyph *a = f.find(U'A');
	const font::Glyph *ga = f.find(U'\uAC00');
	CHECK(a && a->advance == font::kHalf && a->rows[0] == 0x60);
	CHECK(ga && ga->advance == font::kFull);
	CHECK(!f.find(U'Z'));
	// A in pixels 0-3 and b in 4-7, paper 1, ink 3; row 0: A = .XX. and b = X...
	const font::Tile t = font::render_cell(a, f.find(U'b'));
	const uint16_t row0 = uint16_t(t[0] | t[1] << 8);
	// pixels 0..7 = 1 3 3 1 3 1 1 1 -> bits 15..0
	CHECK_EQ(row0, uint16_t(0b01'11'11'01'11'01'01'01));
	const font::Tile blank = font::render_cell(nullptr, nullptr);
	CHECK(blank[0] == 0x55 && blank[1] == 0x55);
	std::string err;
	font::Font bad;
	CHECK(!bad.parse_hex8("0041:4:6F90000000000000\n", &err));  // a half-width glyph using pixel 4+
	CHECK(!bad.parse_hex8("0041:5:6090000000000000\n", &err));
}

TEST_SUITE(layout)
{
	font::Font f = test_font();
	Json doc;
	std::string err;
	CHECK(parse_json(slurp(testdata("layout_vectors.json")), doc, &err));
	const Json *cases = doc.get("cases");
	CHECK(cases && cases->array.size() >= 10);
	if (!cases)
		return;
	for (const Json &c : cases->array) {
		const std::string text = c.get_string("text");
		std::vector<Token> toks;
		CHECK(parse_tags(text, toks, &err));
		GlyphTable glyphs;
		Encoded enc;
		const Json *plain = c.get("plain");
		const Json *fixed = c.get("fixed");
		const bool ok = encode(toks, f, glyphs, plain && plain->boolean ? Form::Plain : Form::Text,
		                       fixed ? int(fixed->number) : 0, enc, &err);
		CHECK(ok);
		if (!ok) {
			std::fprintf(stderr, "layout: '%s': %s\n", text.c_str(), err.c_str());
			continue;
		}
		const std::vector<uint8_t> want = unhex(c.get_string("bytes"));
		if (enc.bytes != want) {
			std::fprintf(stderr, "layout: '%s' encodes to", text.c_str());
			for (uint8_t b : enc.bytes)
				std::fprintf(stderr, " %02X", b);
			std::fprintf(stderr, "\n");
		}
		CHECK(enc.bytes == want);
		CHECK_EQ(enc.tiles, int(c.get("tiles")->number));
		CHECK_EQ(glyphs.size(), size_t(c.get("cells")->number));
		if (const Json *lo = c.get("label_offsets")) {
			CHECK_EQ(enc.item_label_offset.size(), lo->array.size());
			for (size_t i = 0; i < lo->array.size() && i < enc.item_label_offset.size(); ++i)
				CHECK_EQ(enc.item_label_offset[i], uint32_t(lo->array[i].number));
		}
		CHECK_EQ(enc.missing.size(), c.get_string("missing").size());
	}
	for (const Json &c : doc.get("encode_errors")->array) {
		std::vector<Token> toks;
		CHECK(parse_tags(c.get_string("text"), toks, &err));
		GlyphTable glyphs;
		Encoded enc;
		const Json *plain = c.get("plain");
		const Json *fixed = c.get("fixed");
		const bool ok = encode(toks, f, glyphs, plain && plain->boolean ? Form::Plain : Form::Text,
		                       fixed ? int(fixed->number) : 0, enc, &err);
		if (ok)
			std::fprintf(stderr, "layout: '%s' should fail (%s)\n", c.get_string("text").c_str(),
			             c.get_string("why").c_str());
		CHECK(!ok);
	}
	// The same cell twice gets the same glyph; the table holds 0x500 cells.
	GlyphTable g;
	CHECK_EQ(g.glyph_for(f, U'A', U'B'), uint16_t(0x300));
	CHECK_EQ(g.glyph_for(f, U'A', 0), uint16_t(0x301));
	CHECK_EQ(g.glyph_for(f, U'A', U'B'), uint16_t(0x300));
	for (char32_t k = 0; g.size() < kLangGlyphCount; ++k)
		g.glyph_for(f, 0x10000 + k, 0);
	CHECK_EQ(g.glyph_for(f, U'b', U'b'), uint16_t(0));
	CHECK(g.tile(0x300) && !g.tile(0x2FF) && !g.tile(0x800));
}

namespace {

Json lang_doc(const std::string &strings)
{
	Json d;
	std::string err;
	CHECK(parse_json("{\"format\": \"cf2-l10n/1\", \"language\": \"xx\", \"name\": \"Test\", \"strings\": {" + strings +
	                     "}}",
	                 d, &err));
	return d;
}

} // namespace

TEST_SUITE(loader)
{
	SynthRom s;
	font::Font f = test_font();
	Language lang;
	std::string err;
	const Json doc = lang_doc(R"("text.0": "BA", "text.1": "x", "text.7": "{menu:2,0,1}{item:2,0,0,1,0,0}AB{item:6,0,1,0,0,0}b",
	                             "card.3.name": "Ab", "text.2": "", "nosuch.1": "A", "text.0x": "A", "card.3.name2": "A",
	                             "code.206199": "{col:5}AB{col:12}ab", "code.247A56": "A", "text.9": "{bogus}")");
	CHECK(lang.build(doc, f, s.rom, &err));
	const Report &r = lang.report();
	CHECK_EQ(r.translated, 4);  // text.0, text.7, card.3.name, code.206199
	CHECK_EQ(r.empty, 1);
	CHECK_EQ(r.failed, 6);  // text.1 (empty slot), nosuch.1, text.0x, card.3.name2, code.247A56, text.9 (bad tag)
	for (const std::string &m : r.messages)
		std::fprintf(stderr, "  (expected) %s\n", m.c_str());
	CHECK(lang.code() == "xx");
	// text 0 moved to the overlay; its bytes are the encoded translation
	CHECK_EQ(lang.remap(0x2E6200), kOverlayBase);
	CHECK(lang.overlay().size() > 3);
	CHECK(std::vector<uint8_t>(lang.overlay().begin(), lang.overlay().begin() + 3) ==
	      std::vector<uint8_t>({ 0x03, 0x00, 0x00 }));
	// an address with no translation stays
	CHECK_EQ(lang.remap(0x2E6201), uint32_t(0x2E6201));
	// the menu's string and both item labels are mapped (ROM labels at +11 and +19)
	const uint32_t menu = lang.remap(0x2E6210);
	CHECK(menu >= kOverlayBase);
	CHECK_EQ(lang.remap(0x2E6210 + 11), menu + 11);
	CHECK_EQ(lang.remap(0x2E6210 + 19), menu + 20);
	// card 3's name
	CHECK(lang.remap(0x2806A4 + 0x40 * 3) >= kOverlayBase);
	// the yes/no label is padded to its 13 tiles
	const uint32_t yn = lang.remap(0x206199);
	CHECK(yn >= kOverlayBase);
	int tiles = 0;
	for (uint32_t p = yn - kOverlayBase; lang.overlay()[p]; ++tiles)
		p += lang.overlay()[p] >= 1 && lang.overlay()[p] <= 7 ? 2 : 1;
	CHECK_EQ(tiles, 13);
	CHECK(lang.glyph_tile(0x300) != nullptr);
	CHECK(lang.glyph_tile(0x100) == nullptr);

	Json bad;
	CHECK(parse_json("{\"format\": \"other\", \"strings\": {}}", bad, &err));
	CHECK(!lang.build(bad, f, s.rom, &err));
}

TEST_SUITE(hooks)
{
	SynthRom s;
	font::Font f = test_font();
	Language lang;
	std::string err;
	CHECK(lang.build(lang_doc(R"("text.0": "BA\uac00")"), f, s.rom, &err));
	FlatBus bus(s.rom);
	bus.overlay = &lang.overlay();

	// Without a language: the ROM string and the ROM font.
	set_active(nullptr);
	CHECK_EQ(text::string_address(bus, 0), uint32_t(0x2E6200));
	CHECK(l10n::glyph_tile(0x300) == nullptr);

	set_active(&lang);
	const uint32_t at = text::string_address(bus, 0);
	CHECK_EQ(at, kOverlayBase);
	text::TextArea area;
	area.dest = text::tile_address(10);
	area.capacity = 18;
	area.row_width = 18;
	const text::TextResult res = text::draw_text(bus, 0x2E6200, area);  // drawn from the ROM address: remapped
	CHECK_EQ(int(res.status), int(text::TEXT_END));
	CHECK_EQ(int(area.count), 2);  // "BA" in one tile, 가 in the next
	const font::Tile want0 = font::render_cell(f.find(U'B'), f.find(U'A'));
	const font::Tile want1 = font::render_cell(f.find(U'\uAC00'), nullptr);
	bool same = true;
	for (int i = 0; i < 16; ++i) {
		same &= bus.read8(text::tile_address(10) + uint32_t(i)) == want0[size_t(i)];
		same &= bus.read8(text::tile_address(11) + uint32_t(i)) == want1[size_t(i)];
	}
	CHECK(same);
	// recoloured (paper 0, ink 2): ink pixels become 2, paper pixels 0
	text::draw_glyph(bus, text::tile_address(20), 0x300, { 0, 2 });
	const uint16_t row0 = bus.read16(text::tile_address(20));
	const uint16_t src0 = uint16_t(want0[0] | want0[1] << 8);
	uint16_t expect = 0;
	for (int px = 0; px < 8; ++px)
		if ((src0 >> (14 - 2 * px)) & 2)
			expect = uint16_t(expect | 2 << (14 - 2 * px));
	CHECK_EQ(row0, expect);
	set_active(nullptr);
}
