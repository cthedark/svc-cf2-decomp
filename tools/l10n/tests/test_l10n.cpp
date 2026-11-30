// SPDX-License-Identifier: MIT
// ROM-free tests of the language-pack code: JSON reader, tag parser, fonts,
// line layout (cases shared with tools/l10n/test_l10n.py), encoding, the
// language overlay on a synthetic cartridge, the renderer's pack path (wrap,
// row breaks, inserts, numbers, RAM strings) and the area guarantee (the
// renderer never writes a tile outside the area it was given).
//   cf2-l10n-tests [suite]   (suites: json, tags, font, fit, encode, loader, hooks, area, ram)
#include "../../../tests/test.h"

#include "game/font.h"
#include "game/l10n.h"
#include "game/l10n_json.h"
#include "game/l10n_layout.h"
#include "game/l10n_tags.h"
#include "game/text.h"
#include "game/text_render.h"

#include <cstring>
#include <fstream>
#include <random>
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
	std::string d;
	for (char c : h)
		if (c != ' ')
			d.push_back(c);
	std::vector<uint8_t> out;
	for (size_t i = 0; i + 1 < d.size(); i += 2)
		out.push_back(uint8_t(std::stoul(d.substr(i, 2), nullptr, 16)));
	return out;
}

font::Chain test_chain(const char *file = "test.hex8")
{
	font::Font f;
	std::string err;
	const bool ok = f.load_hex8(testdata(file), &err);
	CHECK(ok);
	if (!ok)
		std::fprintf(stderr, "%s\n", err.c_str());
	font::Chain c;
	c.add(f);
	return c;
}

Json load_json(const char *file)
{
	Json d;
	std::string e;
	const bool ok = parse_json(slurp(testdata(file)), d, &e);
	CHECK(ok);
	if (!ok)
		std::fprintf(stderr, "%s: %s\n", file, e.c_str());
	return d;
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
		put32(0x0E0000 + 4 * 3002, 0x2E6240);  // text 3002: a speaker name, 9 glyphs
		put(0x0E6240, { 0xC9, 0xD8, 0xC4, 0xC9, 0xD8, 0xC4, 0xC9, 0xD8, 0xC4, 0x00 });
		put32(0x0E0000 + 4 * 20, 0x2E6260);  // text 20: "x{num}y"
		put(0x0E6260, { 0x41, 0x18, 0x42, 0x00 });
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
	void put(uint32_t a, const std::vector<uint8_t> &b)
	{
		for (size_t i = 0; i < b.size(); ++i)
			write8(a + uint32_t(i), b[i]);
	}

private:
	const std::vector<uint8_t> &m_rom;
	std::vector<uint8_t> m_ram;
};

Json lang_doc(const std::string &strings, const std::string &extra = "")
{
	Json d;
	std::string err;
	CHECK(parse_json("{\"format\": \"cf2-l10n/1\", \"language\": \"xx\", \"name\": \"Test\", " + extra +
	                     "\"strings\": {" + strings + "}}",
	                 d, &err));
	return d;
}

// What row text the shared fit cases describe for pieces [b, e).
std::string row_text(const std::vector<Piece> &line, size_t b, size_t e)
{
	std::string s;
	for (size_t k = b; k < e; ++k) {
		const Piece &p = line[k];
		if (p.kind == Piece::Tiles)
			s += '#';
		else if (p.kind == Piece::Col)
			s += '|';
		else if (p.kind != Piece::Zwsp)
			append_utf8(s, p.cp);
	}
	return s;
}

font::Tile tile_at(FlatBus &bus, uint16_t tile)
{
	font::Tile t{};
	for (int i = 0; i < 16; ++i)
		t[size_t(i)] = bus.read8(text::tile_address(tile) + uint32_t(i));
	return t;
}

// The tiles a strip gives for a line of characters of `f`.
std::vector<font::Tile> strip_of(const font::Chain &f, const std::u32string &s)
{
	std::vector<font::Tile> out;
	font::Strip st;
	for (char32_t c : s) {
		if (c == U' ')
			st.skip(f.glyph_or_fallback(c).advance, out);
		else
			st.draw(f.glyph_or_fallback(c), out);
	}
	st.flush(out);
	return out;
}

} // namespace

TEST_SUITE(json)
{
	Json j;
	std::string err;
	// Not a raw string: MSVC decodes \uXXXX even inside R"(...)" and rejects the lone
	// surrogates of the JSON escape \ud83d\ude00 (C3850). Same bytes as the raw string.
	CHECK(parse_json("{\"a\": [1, -2.5, true, false, null], \"s\": \"x\\\"\\\\\\/\\n\\u00e9\\ud83d\\ude00\", \"o\": {}}", j, &err));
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
	CHECK(parse_tags("{card:name}{card:ability}{text:id}{num:24}{code:1A}{part}", t, &err));
	CHECK(t.size() == 6 && t[0].value == 0x12 && t[1].value == 0x13 && t[2].value == 0x15 && t[3].value == 0x19 &&
	      t[4].kind == Tok::Code && t[4].value == 0x1A && t[5].kind == Tok::Part);
	CHECK(glyph_by_name("star2") == 0x1E8 && glyph_by_name("nosuch") == -1);

	const Json doc = load_json("layout_vectors.json");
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
	font::Chain c = test_chain();
	const font::Font &f = c.fonts()[0];
	CHECK(f.name().find("test font") != std::string::npos);
	const font::Glyph *a = f.find(U'A');
	const font::Glyph *ga = f.find(U'\uAC00');
	CHECK(a && a->advance == font::kHalf && (a->rows[0] >> 8) == 0x60);
	CHECK(ga && ga->advance == font::kFull);
	CHECK(!f.find(U'Z'));
	// A in pixels 0-3 and b in 4-7, paper 1, ink 3; row 0: A = .XX. and b = X...
	const font::Tile t = font::render_cell(a, f.find(U'b'));
	const uint16_t row0 = uint16_t(t[0] | t[1] << 8);
	// pixels 0..7 = 1 3 3 1 3 1 1 1 -> bits 15..0
	CHECK_EQ(row0, uint16_t(0b01'11'11'01'11'01'01'01));
	const font::Tile blank = font::render_cell(nullptr, nullptr);
	CHECK(blank[0] == 0x55 && blank[1] == 0x55);
	// A strip of half-width glyphs gives exactly the old pair cells.
	const std::vector<font::Tile> s = strip_of(c, U"Ab");
	CHECK(s.size() == 1 && s[0] == t);
	CHECK(strip_of(c, U"AbA").size() == 2);
	CHECK(strip_of(c, U"A\uAC00").size() == 2);  // 4 + 8 pixels
	// Errors.
	std::string err;
	font::Font bad;
	CHECK(!bad.parse_hex8("0041:17:6090000000000000\n", &err));  // advance over 16
	CHECK(!bad.parse_hex8("0041:4:609000000000000\n", &err));    // 15 digits
	CHECK(!bad.parse_hex8("0041:4:9:60900000000000000000000000000000\n", &err));  // left over 8
	// The proportional test font: a 16-px row glyph, a combining mark.
	font::Chain p = test_chain("test2.hex8");
	const font::Glyph *m = p.find(U'M');
	CHECK(m && m->advance == 10 && m->rows[0] == 0x8100 && m->width == 8);
	const font::Glyph *mark = p.find(U'\u0E31');
	CHECK(mark && mark->advance == 0 && mark->left == -4);
	// The mark (row 0 = .XX.) is drawn from pixel 5 - 4 = 1 back over its base: ink at pixels 2-3.
	const std::vector<font::Tile> th = strip_of(p, U"\u0E01\u0E31");
	CHECK(th.size() == 1);
	if (th.size() == 1)
		CHECK_EQ(uint16_t(th[0][0] | th[0][1] << 8), uint16_t(0b01'01'11'11'01'01'01'01));
	// A fallback chain: the second font fills in what the first lacks.
	font::Chain both = test_chain("test2.hex8");
	both.add(test_chain().fonts()[0]);
	CHECK(both.find(U'A') && both.find(U'A')->advance == 4);  // only in test.hex8
	CHECK(both.find(U'a')->advance == 5);                      // test2 first
	CHECK(both.glyph_or_fallback(U'Z').advance == 4);          // '?' of test2
}

TEST_SUITE(fit)
{
	const font::Chain f = test_chain("test2.hex8");
	const Json doc = load_json("fit_vectors.json");
	const Json *cases = doc.get("cases");
	CHECK(cases && cases->array.size() >= 20);
	if (!cases)
		return;
	for (const Json &c : cases->array) {
		const std::string text = c.get_string("text");
		std::vector<Token> toks;
		std::string err;
		CHECK(parse_tags(text, toks, &err));
		std::vector<Piece> line = lines_of(toks)[0];
		if (const Json *ins = c.get("inserts"))
			for (Piece &p : line)
				if (p.kind == Piece::Tiles && toks.size() && text.find("{g:") == std::string::npos)
					p.tiles = int(ins->number);
		const bool clip = c.get_string("mode") == "clip";
		const Json *start = c.get("start");
		const Fit r = fit(line, f, int(c.get("room")->number), clip ? Mode::Clip : Mode::Wrap,
		                  start ? int(start->number) : 0);
		const Json *rows = c.get("rows");
		bool same = rows && rows->array.size() == r.rows.size();
		for (size_t i = 0; same && i < r.rows.size(); ++i)
			same = row_text(line, r.rows[i].begin, r.rows[i].end) == rows->array[i].array[0].string &&
			       r.rows[i].tiles == int(rows->array[i].array[1].number);
		const Json *clipped = c.get("clipped");
		same = same && r.clipped == (clipped && clipped->boolean);
		if (!same) {
			std::fprintf(stderr, "fit: '%s' room %d:", text.c_str(), int(c.get("room")->number));
			for (const Row &row : r.rows)
				std::fprintf(stderr, " [%s %d]", row_text(line, row.begin, row.end).c_str(), row.tiles);
			std::fprintf(stderr, "%s\n", r.clipped ? " clipped" : "");
		}
		CHECK(same);
	}
	// Break classes.
	CHECK(is_cjk(U'\u3042') && is_cjk(U'\u4E00') && !is_cjk(U'\uAC00') && !is_cjk(U'a'));
	CHECK(no_break_before(U'\u3002') && no_break_after(U'\u300C') && !no_break_before(U'a'));
}

TEST_SUITE(encode)
{
	const font::Chain f = test_chain();
	const Json doc = load_json("layout_vectors.json");
	for (const Json &c : doc.get("cases")->array) {
		const std::string text = c.get_string("text");
		std::vector<Token> toks;
		std::string err;
		CHECK(parse_tags(text, toks, &err));
		CharTable chars;
		Encoded enc;
		const Json *plain = c.get("plain");
		const Json *ram = c.get("ram");
		const Json *fixed = c.get("fixed");
		const Form form = plain && plain->boolean ? Form::Plain : ram && ram->boolean ? Form::Ram : Form::Text;
		const bool ok = encode(toks, f, chars, form, fixed ? int(fixed->number) : 0, enc, &err);
		CHECK(ok);
		if (!ok) {
			std::fprintf(stderr, "encode: '%s': %s\n", text.c_str(), err.c_str());
			continue;
		}
		const std::vector<uint8_t> want = unhex(c.get_string("bytes"));
		if (enc.bytes != want) {
			std::fprintf(stderr, "encode: '%s' encodes to", text.c_str());
			for (uint8_t b : enc.bytes)
				std::fprintf(stderr, " %02X", b);
			std::fprintf(stderr, "\n");
		}
		CHECK(enc.bytes == want);
		CHECK_EQ(enc.tiles, int(c.get("tiles")->number));
		CHECK_EQ(chars.size(), size_t(c.get("chars")->number));
		if (const Json *lo = c.get("label_offsets")) {
			CHECK_EQ(enc.item_label_offset.size(), lo->array.size());
			for (size_t i = 0; i < lo->array.size() && i < enc.item_label_offset.size(); ++i)
				CHECK_EQ(enc.item_label_offset[i], uint32_t(lo->array[i].number));
		}
		CHECK_EQ(enc.missing.size(), c.get_string("missing").size());
	}
	for (const Json &c : doc.get("encode_errors")->array) {
		std::vector<Token> toks;
		std::string err;
		CHECK(parse_tags(c.get_string("text"), toks, &err));
		CharTable chars;
		Encoded enc;
		const Json *plain = c.get("plain");
		const Json *fixed = c.get("fixed");
		const bool ok = encode(toks, f, chars, plain && plain->boolean ? Form::Plain : Form::Text,
		                       fixed ? int(fixed->number) : 0, enc, &err);
		if (ok)
			std::fprintf(stderr, "encode: '%s' should fail (%s)\n", c.get_string("text").c_str(),
			             c.get_string("why").c_str());
		CHECK(!ok);
	}
	// No budget: 5,000 distinct characters encode, and each keeps its own identity.
	CharTable chars;
	std::u32string many;
	for (char32_t k = 0; k < 5000; ++k)
		many.push_back(0x4E00 + k);
	std::vector<Token> toks(1);
	toks[0].text = many;
	Encoded enc;
	std::string err;
	CHECK(encode(toks, f, chars, Form::Text, 0, enc, &err));
	CHECK_EQ(chars.size(), size_t(5000));
	CHECK_EQ(enc.chars.size(), size_t(5000));
	CHECK(enc.chars.back().second == char32_t(0x4E00 + 4999));
}

TEST_SUITE(loader)
{
	SynthRom s;
	const font::Chain f = test_chain();
	Language lang;
	std::string err;
	const Json doc = lang_doc(R"("text.0": "BA", "text.1": "x", "text.7": "{menu:2,0,1}{item:2,0,0,1,0,0}AB{item:6,0,1,0,0,0}b",
	                             "card.3.name": "Ab", "text.2": "", "nosuch.1": "A", "text.0x": "A", "card.3.name2": "A",
	                             "code.206199": "{col:5}AB{col:12}ab", "code.247A56": "A", "text.9": "{bogus}",
	                             "text.3002": "Haruna", "ram.248FD5": "{part} deck", "ram.999": "A")",
	                          R"("numbers": {"digits": "0123456789", "group": ".", "group_size": 3}, )");
	CHECK(lang.build(doc, f, s.rom, &err));
	const Report &r = lang.report();
	CHECK_EQ(r.translated, 6);  // text.0, text.7, card.3.name, code.206199, text.3002, ram.248FD5
	CHECK_EQ(r.empty, 1);
	CHECK_EQ(r.failed, 7);  // text.1 (empty slot), nosuch.1, text.0x, card.3.name2, code.247A56, text.9, ram.999
	for (const std::string &m : r.messages)
		std::fprintf(stderr, "  (expected) %s\n", m.c_str());
	CHECK(lang.code() == "xx");
	CHECK(lang.numbers().on && lang.numbers().group == U".");
	// text 0 moved to the overlay; its bytes are the encoded translation, its characters by address
	CHECK_EQ(lang.remap(0x2E6200), kOverlayBase);
	CHECK(std::vector<uint8_t>(lang.overlay().begin(), lang.overlay().begin() + 5) ==
	      std::vector<uint8_t>({ 0x03, 0x00, 0x03, 0x01, 0x00 }));
	CHECK(lang.char_at(kOverlayBase) == U'B' && lang.char_at(kOverlayBase + 2) == U'A');
	CHECK(lang.char_at(kOverlayBase + 1) == 0);
	CHECK(lang.char_of_glyph(0x301) == U'A');
	// an address with no translation stays
	CHECK_EQ(lang.remap(0x2E6201), uint32_t(0x2E6201));
	// the menu's string and both item labels are mapped (ROM labels at +11 and +19)
	const uint32_t menu = lang.remap(0x2E6210);
	CHECK(menu >= kOverlayBase);
	CHECK_EQ(lang.remap(0x2E6210 + 11), menu + 11);
	CHECK_EQ(lang.remap(0x2E6210 + 19), menu + 22);
	// card 3's name
	CHECK(lang.remap(0x2806A4 + 0x40 * 3) >= kOverlayBase);
	// the yes/no label ends with a pad to its 13 tiles (07 0D)
	const uint32_t yn = lang.remap(0x206199) - kOverlayBase;
	size_t end = yn;
	while (lang.overlay()[end])
		end += lang.overlay()[end] <= 7 ? 2 : 1;
	CHECK(lang.overlay()[end - 2] == 0x07 && lang.overlay()[end - 1] == 13);
	// a speaker name: remapped where it is drawn, but string_address keeps the ROM copy for saves
	CHECK(lang.remap(0x2E6240) >= kOverlayBase);
	CHECK_EQ(lang.remap_lookup(0x2E6240), uint32_t(0x2E6240));
	CHECK_EQ(lang.remap_lookup(0x2E6200), kOverlayBase);

	Json bad;
	CHECK(parse_json("{\"format\": \"other\", \"strings\": {}}", bad, &err));
	CHECK(!lang.build(bad, f, s.rom, &err));
	CHECK(!lang.build(lang_doc("", R"("numbers": {"digits": "012"}, )"), f, s.rom, &err));
}

TEST_SUITE(hooks)
{
	SynthRom s;
	const font::Chain f = test_chain();
	Language lang;
	std::string err;
	CHECK(lang.build(lang_doc(R"("text.0": "BA\uac00", "text.9": "AAAA AAAA AAAA", "text.20": "n={num}!",
	                             "text.7": "{menu:2,0,1}{item:2,0,0,1,0,0}AAAAAAAAAAAAAA{item:6,0,1,0,0,0}b")"),
	                 f, s.rom, &err));
	FlatBus bus(s.rom);
	bus.overlay = &lang.overlay();

	// Without a language: the ROM string and the ROM font.
	set_active(nullptr);
	CHECK_EQ(text::string_address(bus, 0), uint32_t(0x2E6200));

	set_active(&lang);
	CHECK_EQ(text::string_address(bus, 0), kOverlayBase);
	text::TextArea area;
	area.dest = text::tile_address(10);
	area.capacity = 18;
	area.row_width = 18;
	text::TextResult res = text::draw_text(bus, 0x2E6200, area);  // drawn from the ROM address: remapped
	CHECK_EQ(int(res.status), int(text::TEXT_END));
	CHECK_EQ(int(area.count), 2);  // "BA" in one tile, 가 in the next
	CHECK(tile_at(bus, 10) == font::render_cell(f.find(U'B'), f.find(U'A')));
	CHECK(tile_at(bus, 11) == font::render_cell(f.find(U'\uAC00'), nullptr));
	// recoloured (paper 0, ink 2): ink pixels become 2, paper pixels 0
	area = text::TextArea();
	area.dest = text::tile_address(20);
	area.capacity = 4;
	area.row_width = 4;
	area.colours = { 0, 2 };
	text::draw_text(bus, 0x2E6200, area);
	const font::Tile want0 = font::render_cell(f.find(U'B'), f.find(U'A'));
	const uint16_t row0 = bus.read16(text::tile_address(20));
	const uint16_t src0 = uint16_t(want0[0] | want0[1] << 8);
	uint16_t expect = 0;
	for (int px = 0; px < 8; ++px)
		if ((src0 >> (14 - 2 * px)) & 2)
			expect = uint16_t(expect | 2 << (14 - 2 * px));
	CHECK_EQ(row0, expect);

	// Word wrap in a one-row area (the dialogue box draws one row per call):
	// "AAAA AAAA AAAA" in rows of 5 tiles stops at the row break like a {br}.
	area = text::TextArea();
	area.dest = text::tile_address(40);
	area.capacity = 5;
	area.row_width = 5;
	res = text::draw_text(bus, 0x2E6230, area);
	CHECK_EQ(int(res.status), int(text::TEXT_FULL_AT_BREAK));
	CHECK_EQ(int(res.width), 5);  // "AAAA AAAA": 9 glyphs x 4 px = 36 px = 5 tiles; the third word does not fit
	// the next call goes on with the third word
	CHECK(lang.char_at(res.next) == U'A');
	area = text::TextArea();
	area.dest = text::tile_address(40);
	area.capacity = 5;
	area.row_width = 5;
	res = text::draw_text(bus, res.next, area);
	CHECK_EQ(int(res.status), int(text::TEXT_END));
	CHECK_EQ(int(area.count), 2);

	// A two-row area: the second row starts after the padded first one.
	area = text::TextArea();
	area.dest = text::tile_address(60);
	area.capacity = 6;
	area.row_width = 3;
	res = text::draw_text(bus, 0x2E6230, area);
	CHECK_EQ(int(res.status), int(text::TEXT_FULL_AT_BREAK));
	CHECK_EQ(int(area.count), 6);

	// {num} in the ROM digits (no "numbers" in this pack): one tile per digit.
	bus.write16(0x4140, 1234);
	bus.write16(0x4118, 0);
	bus.write8(0x411C, 1);
	area = text::TextArea();
	area.dest = text::tile_address(80);
	area.capacity = 18;
	area.row_width = 18;
	res = text::draw_text(bus, 0x2E6260, area);
	CHECK_EQ(int(res.status), int(text::TEXT_END));
	CHECK_EQ(int(area.count), 1 + 4 + 1);  // "n=" one tile ('?' twice), 4 digits, "!" one tile
	CHECK_EQ(int(bus.read8(0x411C)), 0);  // the argument was taken once (measuring only peeked)

	// A menu in a 6-wide window (menus use 2 rows: a 12-tile area). The first
	// label (14 x 4 px = 7 tiles) fits its room of 10; row 0's width is the
	// widest right edge, 2 + 7.
	area = text::TextArea();
	area.dest = text::tile_address(100);
	bus.write8(0x415C, 6);  // window width
	bus.write8(0x4158, 2);  // layout: menus use 2 window rows
	res = text::draw_text(bus, 0x2E6210, area);
	CHECK_EQ(int(res.status), int(text::TEXT_CHOICES));
	CHECK_EQ(int(bus.read8(0x4120)), 2 + 7);
	// A label longer than its room is cut, and the items after it are still drawn.
	Language cut;
	CHECK(cut.build(lang_doc(R"("text.7": "{menu:2,0,1}{item:8,0,0,1,0,0}AAAAAAAAAAAA{item:1,1,1,0,0,0}b")"), f,
	                s.rom, &err));
	bus.overlay = &cut.overlay();
	set_active(&cut);
	bus.write8(0x4120, 0);
	bus.write8(0x4121, 0);
	area = text::TextArea();
	area.dest = text::tile_address(100);
	res = text::draw_text(bus, 0x2E6210, area);
	CHECK_EQ(int(bus.read8(0x4120)), 8 + 4);  // 12 - 8 = 4 tiles of room
	CHECK_EQ(int(bus.read8(0x4121)), 1 + 1);  // the second item, on row 1
	set_active(nullptr);
}

// The area guarantee, on random text: the renderer never writes a tile at or
// after `dest + 16 * capacity` and never before `dest` (audit violations stay
// 0), whatever the text, the area shape and the wrapping do.
TEST_SUITE(area)
{
	SynthRom s;
	const font::Chain f = test_chain("test2.hex8");
	std::mt19937 rng(12345);
	const char32_t alphabet[] = U"aaaam i.M  \u3042\u3044\u3002\u300C\u300D\uAC00\u0E01\u0E31\u200B?";
	const size_t na = sizeof(alphabet) / sizeof(alphabet[0]) - 1;
	audit() = Audit();
	audit().on = true;
	int runs = 0;
	for (int iter = 0; iter < 400; ++iter) {
		std::string txt;
		const int len = int(rng() % 60);
		for (int k = 0; k < len; ++k) {
			const unsigned r = rng() % 40;
			if (r == 0)
				txt += "{br}";
			else if (r == 1)
				txt += "{g:HP}";
			else if (r == 2)
				txt += "{num}";
			else
				append_utf8(txt, alphabet[rng() % na]);
		}
		std::string err;
		Language lang;
		CHECK(lang.build(lang_doc("\"text.0\": \"" + txt + "\""), f, s.rom, &err));
		if (lang.report().translated != 1)
			continue;
		FlatBus bus(s.rom);
		bus.overlay = &lang.overlay();
		set_active(&lang);
		bus.write16(0x4140, uint16_t(rng() % 100000));
		bus.write8(0x411C, 8);
		const uint8_t cap = uint8_t(1 + rng() % 40);
		const uint8_t row = uint8_t(rng() % 3 == 0 ? 0 : 1 + rng() % cap);
		uint32_t src = 0x2E6200;
		for (int call = 0; call < 20; ++call) {
			// fill the area's neighbours with a marker; they must survive
			for (uint32_t i = 0; i < 16; ++i) {
				bus.write8(text::tile_address(99) + i, 0xA5);
				bus.write8(text::tile_address(uint16_t(100 + cap)) + i, 0xA5);
			}
			text::TextArea a;
			a.dest = text::tile_address(100);
			a.capacity = cap;
			a.row_width = row;
			const text::TextResult r = text::draw_text(bus, src, a);
			bool kept = true;
			for (uint32_t i = 0; i < 16; ++i)
				kept &= bus.read8(text::tile_address(99) + i) == 0xA5 &&
				        bus.read8(text::tile_address(uint16_t(100 + cap)) + i) == 0xA5;
			CHECK(kept);
			++runs;
			if (r.status == text::TEXT_END || r.status == text::TEXT_YES_NO || r.status == text::TEXT_CHOICES)
				break;
			if (r.next == src)
				break;  // nothing more fits (one piece wider than the area)
			src = r.next;
		}
		set_active(nullptr);
	}
	CHECK(runs > 400);
	CHECK(audit().cells > 1000);
	CHECK_EQ(audit().violations, uint64_t(0));
	audit() = Audit();
}

TEST_SUITE(ram)
{
	SynthRom s;
	const font::Chain f = test_chain();
	Language lang;
	std::string err;
	CHECK(lang.build(lang_doc(R"("text.3002": "Haruna", "card.3.name": "Ab", "ram.248FD5": "{part} aa")",
	                          R"("numbers": {"digits": "0123456789", "group": "a", "group_size": 3}, )"),
	                 f, s.rom, &err));
	FlatBus bus(s.rom);
	bus.overlay = &lang.overlay();
	set_active(&lang);
	// The opponent's name: 0x206ADB copies 7 bytes of text 3002 to 0x42C8.
	bus.put(0x42C8, { 0xC9, 0xD8, 0xC4, 0xC9, 0xD8, 0xC4, 0xC9, 0x00 });
	RamMatch m;
	CHECK(lang.ram_lookup(bus, 0x42C8, m));
	CHECK_EQ(m.text, lang.remap(0x2E6240));
	text::TextArea a;
	a.dest = text::tile_address(10);
	a.capacity = 8;
	uint32_t src = text::kOpponentName;
	CHECK_EQ(int(text::draw_name(bus, src, a)), int(text::TEXT_END));
	CHECK_EQ(int(a.count), 3);  // "Haruna": 6 x 4 px
	CHECK(tile_at(bus, 10) == font::render_cell(&f.glyph_or_fallback(U'H'), f.find(U'a')));
	// The whole name too, and a card name copied to RAM.
	bus.put(0x6000, { 0xC9, 0xD8, 0xC4, 0xC9, 0xD8, 0xC4, 0xC9, 0xD8, 0xC4, 0x00 });
	CHECK(lang.ram_lookup(bus, 0x6000, m));
	bus.put(0x6020, { 0xB0, 0xB1, 0x00 });
	CHECK(lang.ram_lookup(bus, 0x6020, m) && m.text == lang.remap(0x2806A4 + 0x40 * 3));
	// Something else in RAM is drawn as it is.
	bus.put(0x6040, { 0x31, 0x32, 0x00 });
	CHECK(!lang.ram_lookup(bus, 0x6040, m));
	// A deck label built at 0x64D6: name bytes + デッキ (F4 E6 B6) -> "{part} aa".
	bus.put(0x64D6, { 0x53, 0x4E, 0x4B, 0xF4, 0xE6, 0xB6, 0x00 });
	CHECK(lang.ram_lookup(bus, 0x64D6, m) && m.part == 0x64D6 && m.part_len == 3);
	a = text::TextArea();
	a.dest = text::tile_address(30);
	a.capacity = 13;
	a.row_width = 13;
	const text::TextResult r = text::draw_text(bus, 0x64D6, a);
	CHECK_EQ(int(r.status), int(text::TEXT_END));
	CHECK_EQ(int(a.count), 3 + 2);  // S N K in ROM glyphs, then " aa" (12 px)
	uint32_t rom_s = 0;
	for (int i = 0; i < 16; ++i)
		rom_s += bus.read8(text::tile_address(30) + uint32_t(i)) == bus.read8(text::kFontGlyphs + 16 * 0x53 + uint32_t(i));
	CHECK_EQ(rom_s, uint32_t(16));
	// Numbers in the pack's format: 1234567 -> "1a234a567" (9 glyphs x 4 px = 5 tiles).
	bus.write16(0x4140, uint16_t(1234567 & 0xFFFF));
	bus.write16(0x4142, uint16_t(1234567 >> 16));
	bus.write16(0x4118, 0);
	bus.write8(0x411C, 2);
	Language lang2;
	CHECK(lang2.build(lang_doc(R"("text.20": "{num:24}")", R"("numbers": {"group": "a"}, )"), f, s.rom, &err));
	bus.overlay = &lang2.overlay();
	set_active(&lang2);
	a = text::TextArea();
	a.dest = text::tile_address(50);
	a.capacity = 18;
	a.row_width = 18;
	text::draw_text(bus, 0x2E6260, a);
	CHECK_EQ(int(a.count), 5);
	set_active(nullptr);
	// The RAM copy is never changed by any of this.
	CHECK_EQ(int(bus.read8(0x42C8)), 0xC9);
}
