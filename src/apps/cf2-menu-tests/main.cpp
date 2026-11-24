// SPDX-License-Identifier: MIT
// cf2-menu-tests: ROM-free tests of the pack layout (src/game/layout.*) and the
// menu layout (src/game/menu.*), with the cases tools/l10n/test_layout.py runs
// on the Python side (tools/l10n/testdata/menu_vectors.json, layout_cases.json),
// and the check that tools/l10n/layout_schema.json is what layout::schema_json()
// gives.
//
//   cf2-menu-tests [suite]            suites: schema, constraints, cases, vectors, loader, prompt
//   cf2-menu-tests --write-schema     rewrites tools/l10n/layout_schema.json
#include "../../../tests/test.h"

#include "game/font.h"
#include "game/l10n.h"
#include "game/l10n_json.h"
#include "game/layout.h"
#include "game/menu.h"
#include "game/text_render.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <random>
#include <sstream>

using namespace cf2::game;

namespace {

const std::string kSource = CF2_SOURCE_DIR;
const std::string kSchemaPath = kSource + "/tools/l10n/layout_schema.json";

std::string read(const std::string &path)
{
	std::ifstream f(path, std::ios::binary);
	std::stringstream ss;
	ss << f.rdbuf();
	return ss.str();
}

l10n::Json read_json(const std::string &path)
{
	l10n::Json d;
	std::string err;
	if (!l10n::parse_json(read(path), d, &err))
		std::fprintf(stderr, "%s: %s\n", path.c_str(), err.c_str());
	return d;
}

int num(const l10n::Json &j) { return int(j.number); }

menu::Menu menu_of(const l10n::Json &j)
{
	menu::Menu m;
	m.count = num(*j.get("count"));
	m.cursor = num(*j.get("cursor"));
	m.c = num(*j.get("c"));
	for (const l10n::Json &it : j.get("items")->array) {
		menu::Item i;
		i.x = num(it.array[0]);
		i.y = num(it.array[1]);
		i.up = num(it.array[2]);
		i.down = num(it.array[3]);
		i.left = num(it.array[4]);
		i.right = num(it.array[5]);
		m.items.push_back(i);
	}
	return m;
}

} // namespace

// The committed schema is the one the code gives.
TEST_SUITE(schema)
{
	// A Windows checkout with core.autocrlf has CRLF line ends: compare the text, not the bytes.
	std::string have = read(kSchemaPath);
	have.erase(std::remove(have.begin(), have.end(), '\r'), have.end());
	CHECK(have == layout::schema_json());
	if (have != layout::schema_json())
		std::fprintf(stderr, "%s is stale: run cf2-menu-tests --write-schema\n", kSchemaPath.c_str());
	l10n::Json d;
	std::string err;
	CHECK(l10n::parse_json(layout::schema_json(), d, &err));
	CHECK(d.get("fields") && d.get("fields")->array.size() == layout::fields().size());
}

// The constraints as data give the verdict of the checks as they were written
// before (wave 5, layout.cpp), on random tables.
TEST_SUITE(constraints)
{
	using namespace layout;
	auto reference = [](const Table &t) {
		if (t.get(YES_X) >= t.get(NO_X) || t.get(ALT_YES_X) >= t.get(ALT_NO_X))
			return false;
		const int n0 = t.get(LIST_NAME_X), n1 = n0 + t.get(LIST_NAME_TILES);
		const int c0 = t.get(LIST_COUNT_X), c1 = c0 + 5;
		if (n1 > 20 || (n0 < c1 && c0 < n1))
			return false;
		// (wave 8) the card lists' cursor arrow, card_list.cursor.x (a card field: the ROM's 1 here)
		constexpr int cursor = 1;
		if ((n0 <= cursor && cursor < n1) || t.get(LIST_KIND_X) == cursor ||
		    (t.get(ALBUM_NUMBER_X) <= cursor && cursor < t.get(ALBUM_NUMBER_X) + 4))
			return false;
		const int s[3][2] = { { t.get(ALBUM_NUMBER_X), t.get(ALBUM_NUMBER_X) + 4 },
			                  { t.get(ALBUM_NAME_X), t.get(ALBUM_NAME_X) + t.get(ALBUM_NAME_TILES) },
			                  { t.get(ALBUM_COUNT_X), t.get(ALBUM_COUNT_X) + 2 } };
		if (s[1][1] > 20)
			return false;
		for (int i = 0; i < 3; ++i)
			for (int j = i + 1; j < 3; ++j)
				if (s[i][0] < s[j][1] && s[j][0] < s[i][1])
					return false;
		return true;
	};
	std::mt19937 rng(6);
	int ok = 0;
	for (int n = 0; n < 20000; ++n) {
		Table t;
		for (const Field &f : fields()) {
			if (f.id >= COUNT)
				continue;  // the card screens' fields keep the ROM's (their checks are in code)
			if (rng() % 3 == 0)
				t.set(f.key, f.min + int(rng() % unsigned(f.max - f.min + 1)), nullptr);
		}
		const bool want = reference(t);
		ok += want;
		CHECK(t.check(nullptr) == want);
	}
	CHECK(ok > 100);  // both verdicts seen
}

TEST_SUITE(cases)
{
	const l10n::Json d = read_json(kSource + "/tools/l10n/testdata/layout_cases.json");
	int n = 0;
	for (const l10n::Json &c : d.get("cases")->array) {
		layout::Table t;
		std::string err;
		const bool ok = t.load(*c.get("layout"), &err);
		const bool want = c.get("ok")->boolean;
		if (ok != want)
			std::fprintf(stderr, "layout case %d: %s (%s)\n", n, ok ? "accepted" : "refused", err.c_str());
		CHECK(ok == want);
		if (!ok)
			CHECK(!t.any_changed());  // all or nothing
		++n;
	}
	CHECK(n > 20);
	layout::Table t;
	l10n::Json obj;
	std::string err;
	CHECK(l10n::parse_json(R"({"menu.1200": "auto", "menu.7": {"links": "auto", "items": [{"x": 3}]}})", obj, &err));
	CHECK(t.load(obj, &err) && t.menus().size() == 2);
	CHECK(t.menu(1200) && t.menu(1200)->automatic && !t.menu(7)->automatic && t.menu(7)->links_auto);
	CHECK(t.menu(7)->items.size() == 1 && t.menu(7)->items[0].x == 3 && t.menu(7)->items[0].y == -1);
	CHECK(!t.menu(8) && t.any_changed());
}

TEST_SUITE(vectors)
{
	const l10n::Json d = read_json(kSource + "/tools/l10n/testdata/menu_vectors.json");
	for (const l10n::Json &c : d.get("cases")->array) {
		menu::Menu m = menu_of(*c.get("menu"));
		std::vector<int> tiles;
		for (const l10n::Json &t : c.get("tiles")->array)
			tiles.push_back(num(t));
		bool ok = false;
		std::string err;
		if (const l10n::Json *o = c.get("override")) {
			int id = 0;
			menu::Override ov;
			CHECK(layout::Table::read_menu("menu.1", *o, id, ov, &err));
			ok = menu::apply(m, ov, tiles, &err);
		} else {
			ok = menu::auto_layout(m, tiles) && menu::check(m, &err);
		}
		const l10n::Json &e = *c.get("expect");
		const bool want = e.get("ok")->boolean;
		if (ok != want)
			std::fprintf(stderr, "%s: ok=%d (%s)\n", c.get_string("name").c_str(), int(ok), err.c_str());
		CHECK(ok == want);
		if (!ok || !want)
			continue;
		const std::vector<l10n::Json> &items = e.get("items")->array;
		CHECK(items.size() == m.items.size());
		for (size_t i = 0; i < items.size() && i < m.items.size(); ++i) {
			const menu::Item &it = m.items[i];
			const int got[7] = { it.x, it.y, it.up, it.down, it.left, it.right, it.width };
			for (int k = 0; k < 7; ++k)
				if (got[k] != num(items[i].array[size_t(k)])) {
					std::fprintf(stderr, "%s: item %zu field %d: %d, want %d\n", c.get_string("name").c_str(), i, k,
					             got[k], num(items[i].array[size_t(k)]));
					CHECK(false);
				}
		}
	}
}

namespace {

// A cartridge image with made-up strings (no ROM data), as the l10n tests use.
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
		put32(0x0E0000 + 4 * 7, 0x2E6210);  // text 7: a menu with two items on row 0
		put(0x0E6210, { 0x0E, 0x02, 0x00, 0x01, 0x0B, 2, 0, 0, 1, 1, 1, 0x60, 0x0B, 6, 0, 0, 0, 0, 0, 0x61, 0x0B, 0x00 });
		put32(0x0E0000 + 4 * 30, 0x2E6240);  // text 30: "A" then a yes/no prompt
		put(0x0E6240, { 0x41, 0x0C, 0x00 });
		put(0x006199, { 0x40, 0x40, 0x40, 0x40, 0x40, 0x41, 0x42, 0x40, 0x40, 0x40, 0x43, 0x44, 0x45, 0x00 });
		for (uint32_t n = 0; n < 425; ++n)
			put32(0x080000 + 4 * n, 0x2806A4 + 0x40 * n);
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
		if (overlay && a >= l10n::kOverlayBase && a < l10n::kOverlayBase + overlay->size())
			return (*overlay)[a - l10n::kOverlayBase];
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

font::Chain mono()
{
	font::Font f;
	std::string err;
	if (!f.load_hex8(kSource + "/third_party/cf2mono8/cf2mono8.hex8", &err))
		std::fprintf(stderr, "font: %s\n", err.c_str());
	font::Chain c;
	c.add(f);
	return c;
}

l10n::Json pack(const std::string &strings, const std::string &layout_obj)
{
	l10n::Json d;
	std::string err;
	CHECK(l10n::parse_json("{\"format\": \"cf2-l10n/1\", \"language\": \"xx\", " +
	                           (layout_obj.empty() ? std::string() : "\"layout\": " + layout_obj + ", ") +
	                           "\"strings\": {" + strings + "}}",
	                       d, &err));
	return d;
}

bool tile_blank(Bus &b, int tile)
{
	for (uint32_t i = 0; i < 16; ++i)
		if (b.read8(text::tile_address(uint16_t(tile)) + i) != 0xAA)
			return false;
	return true;
}

} // namespace

// The loader lays a translated menu out (menu.auto) and the renderer clips the
// labels to the widths; without a layout the record keeps its numbers.
TEST_SUITE(loader)
{
	SynthRom s;
	const font::Chain f = mono();
	const std::string text7 = R"("text.7": "{menu:2,0,1}{item:2,0,0,1,1,1}AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA{item:6,0,0,0,0,0}b")";
	l10n::Language plain;
	std::string err;
	CHECK(plain.build(pack(text7, ""), f, s.rom, &err));
	const uint32_t at0 = plain.remap(0x2E6210) - l10n::kOverlayBase;
	CHECK(plain.overlay()[at0 + 5] == 2 && !plain.has_layout());
	CHECK(plain.menu_widths(plain.remap(0x2E6210) + 5) == nullptr);

	l10n::Language lang;
	CHECK(lang.build(pack(text7, R"({"menu.auto": 1})"), f, s.rom, &err));
	CHECK(lang.has_layout());
	const uint32_t at = lang.remap(0x2E6210);
	const std::vector<uint8_t> &ov = lang.overlay();
	const uint32_t first = at + 5;  // after 0E count cursor c 0B
	// 40 A = 20 tiles do not fit the 3 tiles up to item 1's cursor, nor do
	// two columns of 1 + 20 and 1 + 1 fit 18 tiles: the wide one is cut to 15
	CHECK_EQ(int(ov[first - l10n::kOverlayBase]), 1);
	const std::vector<uint8_t> *w = lang.menu_widths(first);
	CHECK(w && w->size() == 2 && (*w)[0] == 15 && (*w)[1] == 1);
	CHECK_EQ(int(ov[first - l10n::kOverlayBase + 6 + 80 + 1]), 17);  // item 1: 6 record bytes, 40 two-byte codes, 0B, then its x
	CHECK(lang.laid_out_menus().size() == 1 && lang.laid_out_menus()[0] == 7);

	FlatBus bus(s.rom);
	bus.overlay = &lang.overlay();
	l10n::set_active(&lang);
	CHECK(layout::active() == &lang.layout());
	bus.write8(0x415C, 18);  // window row width
	bus.write8(0x4158, 2);   // two-row menus
	for (uint32_t a = text::tile_address(10); a < text::tile_address(60); ++a)
		bus.write8(a, 0xAA);
	text::TextArea area;
	area.dest = text::tile_address(10);
	area.capacity = 36;
	area.row_width = 18;
	text::draw_text(bus, 0x2E6210, area);
	CHECK_EQ(bus.read32(0x4174), first);
	CHECK(!tile_blank(bus, 10 + 1) && !tile_blank(bus, 10 + 6));  // item 0's label from column 1
	CHECK(!tile_blank(bus, 10 + 15));   // item 0's last tile
	CHECK(tile_blank(bus, 10 + 16));    // item 1's cursor cell: the cut label stops before it
	CHECK(!tile_blank(bus, 10 + 17));   // item 1's label
	CHECK(tile_blank(bus, 10 + 18));    // nothing runs into the next row
	l10n::set_active(nullptr);
	CHECK(layout::active() == nullptr);

	// a refused layout: reported, the strings still load, the ROM layout stays
	l10n::Language bad;
	CHECK(bad.build(pack(text7, R"({"menu.auto": 3})"), f, s.rom, &err));
	CHECK(!bad.has_layout() && bad.report().translated == 1);
	CHECK(!bad.report().messages.empty());
}

// A glossary page (a column list, layout.h): each row's cells start at their
// columns, cut before the next column's cursor cell.
TEST_SUITE(columns)
{
	SynthRom s;
	s.put32(0x0E0000 + 4 * 351, 0x2E6280);
	s.put(0x0E6280, { 0x41, 0x00 });
	const font::Chain f = mono();
	l10n::Language lang;
	std::string err;
	// 16 A (8 tiles) then ideographic spaces then BBBB; a row with {col:}; a row with one cell
	CHECK(lang.build(pack(R"("text.351": "AAAAAAAAAAAAAAAA\u3000\u3000BBBB{br}x{col:9}yyyyyyyyyyyyyyyy{br}C")", ""), f, s.rom,
	                 &err));
	const std::vector<uint8_t> &ov = lang.overlay();
	const uint32_t at = lang.remap(0x2E6280) - l10n::kOverlayBase;
	std::vector<std::vector<int>> rows(1);  // per row: chars before each {col}, as a list of run lengths
	rows.back().push_back(0);
	std::vector<int> cols;
	for (uint32_t p = at; ov[p];) {
		const uint8_t b = ov[p];
		if (b == 0x0B) {
			rows.emplace_back(1, 0);
			++p;
		} else if (b == 0x07) {
			cols.push_back(ov[p + 1]);
			rows.back().push_back(0);
			p += 2;
		} else if (b >= 3 && b <= 6) {
			++rows.back().back();
			p += 2;
		} else {
			++p;
		}
	}
	CHECK(rows.size() == 3);
	CHECK(cols.size() == 2 && cols[0] == 7 && cols[1] == 7);  // {col:9} moved to the list's column 7
	CHECK(rows[0].size() == 2 && rows[0][0] == 12 && rows[0][1] == 4);  // 12 A = 6 tiles (cut), BBBB kept
	CHECK(rows[1].size() == 2 && rows[1][0] == 1 && rows[1][1] == 12);  // the y run cut to 6 tiles
	CHECK(rows[2].size() == 1 && rows[2][0] == 1);

	// text 44's shape: indented entries; a row indented to the second column
	s.put32(0x0E0000 + 4 * 44, 0x2E62A0);
	s.put(0x0E62A0, { 0x41, 0x00 });
	l10n::Language l44;
	CHECK(l44.build(pack(R"("text.44": "\u3000\u3000PP\u3000\u3000QQ{br}\u3000\u3000\u3000\u3000\u3000\u3000\u3000\u3000\u3000\u3000\u3000\u3000RR")", ""),
	                f, s.rom, &err));
	const std::vector<uint8_t> &o44 = l44.overlay();
	std::vector<int> col44;
	int chars = 0;
	for (uint32_t p = l44.remap(0x2E62A0) - l10n::kOverlayBase; o44[p];) {
		if (o44[p] == 0x07) {
			col44.push_back(o44[p + 1]);
			p += 2;
		} else {
			chars += o44[p] >= 3 && o44[p] <= 6;
			p += (o44[p] >= 1 && o44[p] <= 7) ? 2 : 1;
		}
	}
	CHECK(col44.size() == 3 && col44[0] == 2 && col44[1] == 12 && col44[2] == 12);  // PP at 2, QQ and RR at 12
	CHECK(chars == 6);  // the ideographic spaces are gone
}

// The yes/no label at the layout's columns (code.206199 translated).
TEST_SUITE(prompt)
{
	SynthRom s;
	const font::Chain f = mono();
	l10n::Language lang;
	std::string err;
	CHECK(lang.build(pack(R"("code.206199": "YYYYYYYYYYYYYYYYYYYY{col:11}N")",
	                      R"({"prompt.yes_no.yes_x": 3, "prompt.yes_no.no_x": 12})"),
	                 f, s.rom, &err));
	FlatBus bus(s.rom);
	bus.overlay = &lang.overlay();
	l10n::set_active(&lang);
	bus.write8(0x415C, 18);
	bus.write8(0x4158, 2);
	for (uint32_t a = text::tile_address(10); a < text::tile_address(60); ++a)
		bus.write8(a, 0xAA);
	text::TextArea area;
	area.dest = text::tile_address(10);
	area.capacity = 54;
	area.row_width = 18;
	const text::TextResult r = text::draw_text(bus, 0x2E6240, area);
	CHECK_EQ(int(r.status), int(text::TEXT_YES_NO));
	auto tile = [&](int t) {
		font::Tile out{};
		for (uint32_t i = 0; i < 16; ++i)
			out[i] = bus.read8(text::tile_address(uint16_t(t)) + i);
		return out;
	};
	const int row = 10 + 18;  // the prompt row: one window row down in a two-row layout
	CHECK(tile(row + 3) == font::render_cell(f.find(U'Y'), f.find(U'Y')));
	CHECK(tile(row + 10) == tile(row + 3));  // 16 Y = 8 tiles: cut before the "no" cursor
	CHECK(tile(row + 11) == tile(row + 0));  // the "no" cursor cell stays blank
	CHECK(tile(row + 12) == font::render_cell(f.find(U'N'), nullptr));
	l10n::set_active(nullptr);

	// a 2-choice list with the layout's column: the labels from tile 10 + x,
	// each reporting x + its tiles as the row width (0x4121 / 0x4125)
	s.put32(0x0E0000 + 4 * 31, 0x2E6250);
	s.put(0x0E6250, { 0x09, 0x41, 0x0B, 0x42, 0x0B, 0x00 });
	l10n::Language ch;
	CHECK(ch.build(pack(R"("text.31": "{choice2}YY{br}N{br}")", R"({"prompt.choice.x": 4})"), f, s.rom, &err));
	bus.overlay = &ch.overlay();
	l10n::set_active(&ch);
	for (uint32_t a = text::tile_address(10); a < text::tile_address(60); ++a)
		bus.write8(a, 0xAA);
	bus.write8(0x4120, 0);  // row 0 empty: the list starts on row 0
	area = text::TextArea();
	area.dest = text::tile_address(10);
	area.capacity = 54;
	area.row_width = 18;
	text::draw_text(bus, 0x2E6250, area);
	CHECK(tile_blank(bus, 10 + 2) && tile_blank(bus, 10 + 3));  // not at the ROM's column 2
	CHECK(tile(10 + 4) == font::render_cell(f.find(U'Y'), f.find(U'Y')));
	CHECK(tile(10 + 18 + 4) == font::render_cell(f.find(U'N'), nullptr));
	CHECK_EQ(int(bus.read8(0x4120)), 5);  // each choice reports x + its tiles
	CHECK_EQ(int(bus.read8(0x4121)), 5);
	l10n::set_active(nullptr);
}

int main(int argc, char **argv)
{
	if (argc > 1 && std::strcmp(argv[1], "--write-schema") == 0) {
		std::ofstream(kSchemaPath, std::ios::binary) << layout::schema_json();
		std::printf("wrote %s\n", kSchemaPath.c_str());
		return 0;
	}
	auto &s = t::suites();
	if (argc > 1) {
		auto it = s.find(argv[1]);
		if (it == s.end()) {
			std::fprintf(stderr, "no suite %s\n", argv[1]);
			return 1;
		}
		it->second();
	} else {
		for (auto &[name, fn] : s)
			fn();
	}
	if (t::failures())
		std::fprintf(stderr, "%d check(s) failed\n", t::failures());
	return t::failures() ? 1 : 0;
}
