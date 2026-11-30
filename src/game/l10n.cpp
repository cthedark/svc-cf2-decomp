// SPDX-License-Identifier: MIT
#include "l10n.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace cf2::game::l10n {

namespace {

const Language *g_active = nullptr;
Audit g_audit;

constexpr uint32_t kCart = 0x200000;
constexpr uint32_t kTextTable = 0x0E0000, kTextSlots = 6250;  // ROM offsets (docs/formats.md)
constexpr uint32_t kCardTable = 0x080000, kCardCount = 425;
constexpr uint32_t kDebugTable = 0x042EF8, kDebugCount = 24;
constexpr uint32_t kNameEntryGrid = 0x247A56;  // not translatable as text (docs/l10n.md)
// Text ids the game copies into RAM that is saved: 0x206ADB copies string
// 3001 + n (at most 7 bytes) to the opponent's name at 0x42C8.
constexpr unsigned kRamNamesFirst = 3000, kRamNamesLast = 3099;
constexpr size_t kOpponentNameCopy = 7;

// Kept in step with CODE_STRINGS in tools/l10n/export.py (test_l10n.py checks).
const std::vector<CodeString> kCodeStrings = {
	{ 0x206199, 13 }, { 0x2061A7, 10 }, { 0x2196B2, 1 }, { 0x219706, 2 }, { 0x23B6F9, 1 }, { 0x24E6FA, 1 },
};

// Kept in step with RAM_FORMATS in tools/l10n/export.py (test_l10n.py checks).
const std::vector<RamFormat> kRamFormats = {
	{ "ram.248FD5", { 0xF4, 0xE6, 0xB6 },
	  "a deck's label: the deck's name from the save, then \xE3\x83\x87\xE3\x83\x83\xE3\x82\xAD (built by 0x248FD5 "
	  "at RAM 0x64D6)" },
};

uint32_t rom32(const std::vector<uint8_t> &rom, uint32_t off)
{
	if (off + 4 > rom.size())
		return 0xFFFFFFFF;
	return uint32_t(rom[off]) | uint32_t(rom[off + 1]) << 8 | uint32_t(rom[off + 2]) << 16 |
	       uint32_t(rom[off + 3]) << 24;
}

// The ROM offsets of the item labels of the menu record in the ROM string at
// `off` (docs/formats.md, Menu records), empty when it has none.
std::vector<uint32_t> rom_menu_labels(const std::vector<uint8_t> &rom, uint32_t off)
{
	std::vector<uint32_t> labels;
	uint32_t p = off;
	auto at = [&](uint32_t q) -> int { return q < rom.size() ? rom[q] : -1; };
	for (int guard = 0; guard < 4096; ++guard) {
		const int b = at(p);
		if (b <= 0)
			return labels;
		if (b >= 1 && b <= 8) {  // two-byte glyphs and 08 xx
			p += 2;
			continue;
		}
		if (b != 0x0E) {
			++p;
			continue;
		}
		const int count = at(p + 1);
		p += 5;  // 0E count cursor c 0B
		for (int i = 0; i < count; ++i) {
			p += 6;  // x y up down left right
			labels.push_back(p);
			while (at(p) > 0 && at(p) != 0x0B)
				p += (at(p) >= 1 && at(p) <= 7) ? 2 : 1;
			if (at(p) != 0x0B)
				return labels;
			++p;
		}
		return labels;
	}
	return labels;
}

// --- column lists (layout::ColumnList) -------------------------------------------

bool blank(char32_t c) { return c == U' ' || c == 0x3000; }

int cell_tiles(const std::vector<Token> &cell, const font::Chain &fonts)
{
	const std::vector<std::vector<Piece>> lines = lines_of(cell);
	return lines.empty() ? 0 : measure(lines[0], fonts);
}

// Cuts `cell` from the end until it takes at most `room` tiles.
void cut(std::vector<Token> &cell, int room, const font::Chain &fonts)
{
	while (!cell.empty() && cell_tiles(cell, fonts) > room) {
		Token &t = cell.back();
		if (t.kind == Tok::Text && t.text.size() > 1)
			t.text.pop_back();
		else
			cell.pop_back();
	}
	while (!cell.empty() && cell.back().kind == Tok::Text && !cell.back().text.empty() && blank(cell.back().text.back())) {
		cell.back().text.pop_back();
		if (cell.back().text.empty())
			cell.pop_back();
	}
}

// One row of a column list: its cells, split at the first {col:} or the first
// run of U+3000 after the row's indent, blanks around the split dropped.
std::vector<std::vector<Token>> cells_of(const std::vector<Token> &row_in, const layout::ColumnList &cl)
{
	// the row's indent: a row indented up to the second column's cursor cell has
	// only a second-column entry (text 44, row 1)
	std::vector<Token> row = row_in;
	int indent = 0;  // in half tiles: U+3000 is a tile, U+0020 half of one
	while (!row.empty() && row.front().kind == Tok::Text &&
	       (row.front().text.empty() || blank(row.front().text.front()))) {
		if (!row.front().text.empty()) {
			indent += row.front().text.front() == 0x3000 ? 2 : 1;
			row.front().text.erase(row.front().text.begin());
		}
		if (row.front().text.empty())
			row.erase(row.begin());
	}
	std::vector<std::vector<Token>> cells(1);
	bool split = false;
	for (const Token &t : row) {
		if (split) {
			cells.back().push_back(t);
			continue;
		}
		if (t.kind == Tok::Col) {
			cells.emplace_back();
			split = true;
			continue;
		}
		if (t.kind == Tok::Text) {
			const size_t at = t.text.find(char32_t(0x3000));
			if (at != std::u32string::npos) {
				Token left = t, right = t;
				left.text = t.text.substr(0, at);
				size_t b = at;
				while (b < t.text.size() && blank(t.text[b]))
					++b;
				right.text = t.text.substr(b);
				if (!left.text.empty())
					cells.back().push_back(left);
				cells.emplace_back();
				if (!right.text.empty())
					cells.back().push_back(right);
				split = true;
				continue;
			}
		}
		cells.back().push_back(t);
	}
	if (cells.size() == 1 && indent >= 2 * (cl.col[1] - 1))
		cells.insert(cells.begin(), std::vector<Token>());
	for (auto &c : cells) {  // leading blanks
		while (!c.empty() && c.front().kind == Tok::Text && !c.front().text.empty() && blank(c.front().text.front())) {
			c.front().text.erase(c.front().text.begin());
			if (c.front().text.empty())
				c.erase(c.begin());
		}
	}
	return cells;
}

// Rewrites a translation of a column list so that every cell starts at its
// column and is cut before the next column's cursor cell (layout.h).
std::vector<Token> columnize(const std::vector<Token> &toks, const layout::ColumnList &cl, const font::Chain &fonts)
{
	std::vector<Token> out;
	std::vector<Token> row;
	auto flush = [&]() {
		std::vector<std::vector<Token>> cells = cells_of(row, cl);
		for (size_t k = 0; k < cells.size() && k < 2; ++k) {
			const int start = cl.col[k];
			const int end = k == 0 ? cl.col[1] - 1 : cl.row_tiles;  // the next cursor cell, or the row's end
			cut(cells[k], end - start, fonts);
			if (cells[k].empty() && k == 0)
				continue;  // a row with only a second entry
			if (k > 0 || start > 0) {
				Token c;
				c.kind = Tok::Col;
				c.value = uint16_t(start);
				out.push_back(c);
			}
			out.insert(out.end(), cells[k].begin(), cells[k].end());
		}
		row.clear();
	};
	for (const Token &t : toks) {
		if (t.kind == Tok::Br) {
			flush();
			out.push_back(t);
		} else {
			row.push_back(t);
		}
	}
	flush();
	return out;
}

// The bytes of the ROM string at `off`, without its 00 (at most `max`).
std::string rom_bytes(const std::vector<uint8_t> &rom, uint32_t off, size_t max = 256)
{
	std::string s;
	while (off < rom.size() && rom[off] != 0 && s.size() < max)
		s.push_back(char(rom[off++]));
	return s;
}

std::string read_file(const std::string &path, bool *ok)
{
	std::ifstream f(path, std::ios::binary);
	*ok = bool(f);
	std::stringstream ss;
	ss << f.rdbuf();
	return ss.str();
}

std::string dir_of(const std::string &path)
{
	const size_t s = path.find_last_of("/\\");
	return s == std::string::npos ? std::string(".") : path.substr(0, s);
}

// "/x", "\x", "C:/x" or "C:\x".
bool is_absolute(const std::string &p)
{
	if (!p.empty() && (p[0] == '/' || p[0] == '\\'))
		return true;
	return p.size() >= 3 && ((p[0] | 0x20) >= 'a' && (p[0] | 0x20) <= 'z') && p[1] == ':' &&
	       (p[2] == '/' || p[2] == '\\');
}

bool file_exists(const std::string &path)
{
	std::ifstream f(path);
	return bool(f);
}

// A font named in a language file: a path relative to the language file, or a
// font id found as ../third_party/<id>/<id>.hex8 or <id>.hex8 next to it.
std::string find_font(const std::string &lang_path, const std::string &font, std::string *tried)
{
	const std::string dir = dir_of(lang_path);
	std::vector<std::string> tries;
	if (is_absolute(font))
		tries.push_back(font);
	else if (font.find('/') != std::string::npos || font.find(".hex8") != std::string::npos)
		tries.push_back(dir + "/" + font);
	else
		tries = { dir + "/../third_party/" + font + "/" + font + ".hex8", dir + "/" + font + ".hex8" };
	for (const std::string &t : tries)
		if (file_exists(t))
			return t;
	*tried = tries[0];
	return {};
}

} // namespace

const Language *active() { return g_active; }
void set_active(const Language *lang)
{
	// A pack's layout becomes the active layout table with it (a table set
	// some other way, CF2_LAYOUT, is left alone by a pack without one).
	if (g_active && layout::active() == &g_active->layout())
		layout::set_active(nullptr);
	g_active = lang;
	if (lang && lang->has_layout())
		layout::set_active(&lang->layout());
}
const std::vector<CodeString> &code_strings() { return kCodeStrings; }
const std::vector<RamFormat> &ram_formats() { return kRamFormats; }
Audit &audit() { return g_audit; }

void Audit::cell(uint16_t tile, bool inside)
{
	if (!on)
		return;
	++cells;
	if (!inside)
		++violations;
	tiles.insert(tile);
}

void Audit::rom_source(Bus &bus, uint32_t src)
{
	if (!on || !active())
		return;
	src &= 0xFFFFFF;
	Source &s = rom_text[src];
	if (s.draws++ == 0 && src < kCart)
		for (uint32_t i = 0; i < 24; ++i)
			s.bytes.push_back(bus.read8(src + i));
}

std::vector<uint8_t> chip_image(const Language &lang)
{
	std::vector<uint8_t> img = lang.overlay();
	img.resize(kOverlayMax, 0xFF);
	return img;
}

uint32_t Language::remap(uint32_t addr) const
{
	const auto it = m_remap.find(addr & 0xFFFFFF);
	return it == m_remap.end() ? addr : it->second;
}

uint32_t Language::remap_lookup(uint32_t addr) const
{
	return m_keep_rom.count(addr & 0xFFFFFF) ? addr : remap(addr);
}

char32_t Language::char_at(uint32_t addr) const
{
	addr &= 0xFFFFFF;
	if (addr < kOverlayBase || addr - kOverlayBase >= m_cp_at.size())
		return 0;
	return m_cp_at[addr - kOverlayBase];
}

char32_t Language::char_of_glyph(uint16_t glyph) const
{
	if (glyph < kCharGlyphFirst || glyph >= kCharGlyphFirst + kCharGlyphCount)
		return 0;
	return m_chars.at(glyph - kCharGlyphFirst);
}

bool Language::ram_lookup(Bus &bus, uint32_t addr, RamMatch &out) const
{
	std::string s;
	for (uint32_t i = 0; i < 40; ++i) {
		const uint8_t b = bus.read8(addr + i);
		if (!b)
			break;
		s.push_back(char(b));
	}
	if (s.empty())
		return false;
	const auto it = m_by_bytes.find(s);
	if (it != m_by_bytes.end()) {
		out = RamMatch();
		out.text = it->second;
		return true;
	}
	for (const auto &[fmt, at] : m_formats) {
		const size_t n = fmt->suffix.size();
		if (s.size() > n && s.compare(s.size() - n, n, std::string(fmt->suffix.begin(), fmt->suffix.end())) == 0) {
			out.text = at;
			out.part = addr;
			out.part_len = uint8_t(s.size() - n);
			return true;
		}
	}
	return false;
}

bool Language::load(const std::string &path, const std::vector<uint8_t> &rom, std::string *err)
{
	bool ok = false;
	const std::string text = read_file(path, &ok);
	if (!ok) {
		if (err)
			*err = "cannot open language file " + path;
		return false;
	}
	Json doc;
	std::string e;
	if (!parse_json(text, doc, &e)) {
		if (err)
			*err = path + ": " + e;
		return false;
	}
	// "fonts": a fallback chain, first font first; or "font": one font.
	std::vector<std::string> names;
	if (const Json *fs = doc.get("fonts")) {
		if (fs->type != Json::Array || fs->array.empty()) {
			if (err)
				*err = path + ": \"fonts\" must be a list of font names";
			return false;
		}
		for (const Json &n : fs->array) {
			if (n.type != Json::String) {
				if (err)
					*err = path + ": \"fonts\" must be a list of font names";
				return false;
			}
			names.push_back(n.string);
		}
	} else {
		names.push_back(doc.get_string("font", "cf2mono8"));
	}
	font::Chain chain;
	for (const std::string &n : names) {
		std::string tried;
		const std::string fp = find_font(path, n, &tried);
		if (fp.empty()) {
			if (err)
				*err = path + ": font '" + n + "' not found (tried " + tried + ")";
			return false;
		}
		font::Font f;
		if (!f.load_hex8(fp, err))
			return false;
		chain.add(f);
	}
	return build(doc, chain, rom, err);
}

bool Language::read_numbers(const Json &doc, std::string *err)
{
	m_numbers = NumberFormat();
	const Json *n = doc.get("numbers");
	if (!n)
		return true;
	if (n->type != Json::Object) {
		if (err)
			*err = "\"numbers\" must be an object";
		return false;
	}
	m_numbers.on = true;
	m_numbers.digits = utf8_to_u32(n->get_string("digits", "0123456789"));
	m_numbers.group = utf8_to_u32(n->get_string("group", ""));
	if (const Json *g = n->get("group_size"))
		m_numbers.group_size = int(g->number);
	if (m_numbers.digits.size() != 10 || m_numbers.group_size < 1 || m_numbers.group_size > 8) {
		if (err)
			*err = "\"numbers\": \"digits\" must be 10 characters and \"group_size\" 1-8";
		return false;
	}
	return true;
}

bool Language::build(const Json &doc, const font::Chain &fonts, const std::vector<uint8_t> &rom, std::string *err)
{
	if (doc.type != Json::Object || doc.get_string("format") != "cf2-l10n/1") {
		if (err)
			*err = "not a cf2-l10n/1 language file (\"format\" missing or different)";
		return false;
	}
	const Json *strings = doc.get("strings");
	if (!strings || strings->type != Json::Object) {
		if (err)
			*err = "language file has no \"strings\" object";
		return false;
	}
	if (fonts.empty()) {
		if (err)
			*err = "no font";
		return false;
	}
	m_code = doc.get_string("language");
	m_name = doc.get_string("name", m_code);
	m_fonts = fonts;
	m_chars = CharTable();
	m_overlay.clear();
	m_cp_at.clear();
	m_remap.clear();
	m_keep_rom.clear();
	m_by_bytes.clear();
	m_formats.clear();
	m_report = Report();
	if (!read_numbers(doc, err))
		return false;
	read_layout(doc);
	// name entry (names worker): a refused object keeps the ROM's grid
	m_names = name_entry::Pack();
	m_has_names = false;
	if (const Json *ne = doc.get("name_entry")) {
		std::string e;
		m_has_names = m_names.parse(*ne, &e);
		if (!m_has_names)
			m_report.messages.push_back(e);
	}
	for (const auto &[key, value] : strings->object) {
		if (value.type != Json::String) {
			++m_report.failed;
			m_report.messages.push_back(key + ": not a string");
			continue;
		}
		if (value.string.empty()) {
			++m_report.empty;
			continue;
		}
		if (add(key, value.string, rom))
			++m_report.translated;
		else
			++m_report.failed;
	}
	lay_out_menus();
	return true;
}

// --- layout -------------------------------------------------------------------

// The pack's "layout" object, all or nothing (layout::Table::load): a layout
// that is refused leaves the ROM's and is reported; the strings still load.
void Language::read_layout(const Json &doc)
{
	m_layout.reset();
	m_menu_strings.clear();
	m_menu_width.clear();
	m_laid_out.clear();
	const Json *obj = doc.get("layout");
	if (!obj)
		return;
	std::string e;
	if (!m_layout.load(*obj, &e)) {
		m_layout.reset();
		m_report.messages.push_back(e + " (the layout is not used)");
	}
}

const std::vector<uint8_t> *Language::menu_widths(uint32_t first_item) const
{
	const auto it = m_menu_width.find(first_item & 0xFFFFFF);
	return it == m_menu_width.end() ? nullptr : &it->second;
}

// Keeps what the layout needs of a translated menu string: its record as
// written and each label's width in tiles.
void Language::note_menu(int id, uint32_t at, const std::vector<Token> &toks, const Encoded &enc)
{
	MenuString ms;
	ms.id = id;
	ms.at = at;
	ms.label = enc.item_label_offset;
	std::vector<size_t> item_tok;
	for (size_t i = 0; i < toks.size(); ++i) {
		if (toks[i].kind == Tok::Menu) {
			ms.record.count = toks[i].v[0];
			ms.record.cursor = toks[i].v[1];
			ms.record.c = toks[i].v[2];
		} else if (toks[i].kind == Tok::Item) {
			item_tok.push_back(i);
			menu::Item it;
			it.x = toks[i].v[0];
			it.y = toks[i].v[1];
			it.up = toks[i].v[2];
			it.down = toks[i].v[3];
			it.left = toks[i].v[4];
			it.right = toks[i].v[5];
			ms.record.items.push_back(it);
		}
	}
	for (size_t k = 0; k < item_tok.size(); ++k) {
		const size_t end = k + 1 < item_tok.size() ? item_tok[k + 1] : toks.size();
		const std::vector<Token> sub(toks.begin() + long(item_tok[k]), toks.begin() + long(end));
		const std::vector<std::vector<Piece>> lines = lines_of(sub);
		ms.tiles.push_back(lines.empty() ? 0 : measure(lines[0], m_fonts));
	}
	if (ms.record.items.size() == ms.label.size() && !ms.label.empty())
		m_menu_strings.push_back(std::move(ms));
}

// Lays out the translated menus the layout names ("menu.<id>") or all of them
// ("menu.auto": 1), writes the new numbers into each record in the overlay
// and keeps the label widths for the renderer. A menu whose layout fails keeps
// the translation's numbers and is reported.
void Language::lay_out_menus()
{
	const bool all = m_layout.get(layout::MENU_AUTO) != 0;
	for (const MenuString &ms : m_menu_strings) {
		const menu::Override *o = m_layout.menu(ms.id);
		if (!o && !all)
			continue;
		menu::Menu m = ms.record;
		std::string e;
		bool ok = false;
		if (o) {
			ok = menu::apply(m, *o, ms.tiles, &e);
		} else {
			ok = menu::auto_layout(m, ms.tiles) && menu::check(m, &e);
			if (!ok && e.empty())
				e = "no item the cursor can reach";
		}
		if (!ok) {
			m_report.messages.push_back("layout: menu." + std::to_string(ms.id) + ": " + e +
			                            " (the translation's own numbers are used)");
			continue;
		}
		std::vector<uint8_t> widths;
		for (size_t i = 0; i < m.items.size(); ++i) {
			const menu::Item &it = m.items[i];
			uint8_t *rec = &m_overlay[ms.at - kOverlayBase + ms.label[i] - 6];
			const int v[6] = { it.x, it.y, it.up, it.down, it.left, it.right };
			for (int k = 0; k < 6; ++k)
				rec[k] = uint8_t(v[k]);
			widths.push_back(uint8_t(it.width));
			if (ms.tiles[i] > it.width)
				m_report.messages.push_back("layout: menu." + std::to_string(ms.id) + " item " + std::to_string(i) +
				                            ": " + std::to_string(ms.tiles[i]) + " tiles, cut to " +
				                            std::to_string(it.width));
		}
		m_menu_width[ms.at + ms.label[0] - 6] = std::move(widths);
		m_laid_out.push_back(ms.id);
	}
}

// Encodes one translation into the overlay and maps its ROM source to it.
bool Language::add(const std::string &key, const std::string &text, const std::vector<uint8_t> &rom)
{
	auto fail = [&](const std::string &why) {
		m_report.messages.push_back(key + ": " + why);
		return false;
	};
	// Where the ROM keeps the string this key replaces, and how it is drawn.
	uint32_t src = 0;  // ROM offset
	Form form = Form::Text;
	int fixed = 0;
	unsigned n = 0;
	char field[16] = {};
	const RamFormat *ram_format = nullptr;
	bool ram_name = false;
	if (std::sscanf(key.c_str(), "text.%u", &n) == 1 && key == "text." + std::to_string(n)) {
		if (n >= kTextSlots)
			return fail("no such text id");
		const uint32_t v = rom32(rom, kTextTable + 4 * n);
		if (v == 0xFFFFFFFF || v < kCart)
			return fail("empty text slot");
		src = v - kCart;
		ram_name = n >= kRamNamesFirst && n <= kRamNamesLast;
	} else if (std::sscanf(key.c_str(), "card.%u.%15s", &n, field) == 2) {
		const std::string fld = field;
		if (n == 0 || n >= kCardCount || (fld != "name" && fld != "ability"))
			return fail("no such card field");
		src = rom32(rom, kCardTable + 4 * n) - kCart + (fld == "name" ? 0x00 : 0x10);
		if (src < rom.size() && rom[src] == 0)
			return fail("the card has no " + fld + " in the ROM");
		form = Form::Plain;
	} else if (std::sscanf(key.c_str(), "debug.%u", &n) == 1 && key == "debug." + std::to_string(n)) {
		if (n >= kDebugCount)
			return fail("no such debug label");
		src = rom32(rom, kDebugTable + 4 * n) - kCart;
		form = Form::Plain;
		fixed = 8;
	} else if (key.rfind("code.", 0) == 0) {
		const uint32_t addr = uint32_t(std::strtoul(key.c_str() + 5, nullptr, 16));
		if (addr == kNameEntryGrid)
			return fail("the name entry grid cannot be translated as text (docs/l10n.md)");
		const CodeString *cs = nullptr;
		for (const CodeString &c : kCodeStrings)
			if (c.addr == addr)
				cs = &c;
		if (!cs)
			return fail("not a known string in the program");
		src = addr - kCart;
		form = Form::Plain;
		fixed = cs->tiles;
	} else if (key.rfind("ram.", 0) == 0) {
		for (const RamFormat &f : kRamFormats)
			if (key == f.key)
				ram_format = &f;
		if (!ram_format)
			return fail("not a known string the game builds in RAM");
		form = Form::Ram;
	} else {
		return fail("unknown key");
	}
	if (!ram_format && src >= rom.size())
		return fail("source outside the ROM");

	std::vector<Token> toks;
	std::string e;
	if (!parse_tags(text, toks, &e))
		return fail(e);
	if (key.rfind("text.", 0) == 0)
		if (const layout::ColumnList *cl = layout::column_list(int(n)))  // a list with fixed columns (layout.h),
			toks = columnize(toks, layout::on_table(*cl, m_layout), m_fonts);  // at the pack's columns
	Encoded enc;
	if (!encode(toks, m_fonts, m_chars, form, fixed, enc, &e))
		return fail(e);
	if (m_overlay.size() + enc.bytes.size() > kOverlayMax)
		return fail("the overlay is full (2 MiB)");
	if (!enc.missing.empty()) {
		std::string chars;
		for (char32_t c : enc.missing)
			append_utf8(chars, c);
		m_report.messages.push_back(key + ": not in the fonts, drawn as '?': " + chars);
	}
	const uint32_t at = kOverlayBase + uint32_t(m_overlay.size());
	m_overlay.insert(m_overlay.end(), enc.bytes.begin(), enc.bytes.end());
	m_cp_at.resize(m_overlay.size(), 0);
	for (const auto &[off, c] : enc.chars)
		m_cp_at[at - kOverlayBase + off] = c;
	if (ram_format) {
		m_formats.emplace_back(ram_format, at);
		return true;
	}
	m_remap[src + kCart] = at;
	// A copy of this string in RAM is drawn as its translation (ram_lookup).
	const std::string bytes = rom_bytes(rom, src, form == Form::Plain ? 16 : 256);
	if (!bytes.empty())
		m_by_bytes.emplace(bytes, at);
	if (ram_name) {
		m_keep_rom.insert(src + kCart);
		if (bytes.size() > kOpponentNameCopy)
			m_by_bytes.emplace(bytes.substr(0, kOpponentNameCopy), at);
	}
	if (!enc.item_label_offset.empty() && key.rfind("text.", 0) == 0)
		note_menu(int(n), at, toks, enc);  // for the layout (lay_out_menus)
	// Code may point straight at a menu item's label (0x232E5F does), so map those too.
	if (!enc.item_label_offset.empty()) {
		const std::vector<uint32_t> labels = rom_menu_labels(rom, src);
		if (labels.size() == enc.item_label_offset.size())
			for (size_t i = 0; i < labels.size(); ++i)
				m_remap[labels[i] + kCart] = at + enc.item_label_offset[i];
	}
	return true;
}

} // namespace cf2::game::l10n
