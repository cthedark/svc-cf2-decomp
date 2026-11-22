// SPDX-License-Identifier: MIT
#include "l10n.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace cf2::game::l10n {

namespace {

const Language *g_active = nullptr;

constexpr uint32_t kCart = 0x200000;
constexpr uint32_t kTextTable = 0x0E0000, kTextSlots = 6250;  // ROM offsets (docs/formats.md)
constexpr uint32_t kCardTable = 0x080000, kCardCount = 425;
constexpr uint32_t kDebugTable = 0x042EF8, kDebugCount = 24;
constexpr uint32_t kNameEntryGrid = 0x247A56;  // not translatable as text (docs/l10n.md)

// Kept in step with CODE_STRINGS in tools/l10n/export.py (test_l10n.py checks).
const std::vector<CodeString> kCodeStrings = {
	{ 0x206199, 13 }, { 0x2061A7, 10 }, { 0x2196B2, 1 }, { 0x219706, 2 }, { 0x23B6F9, 1 }, { 0x24E6FA, 1 },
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

bool file_exists(const std::string &path)
{
	std::ifstream f(path);
	return bool(f);
}

} // namespace

const Language *active() { return g_active; }
void set_active(const Language *lang) { g_active = lang; }
const std::vector<CodeString> &code_strings() { return kCodeStrings; }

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
	// "font": a path relative to the language file, or a font id found as
	// ../third_party/<id>/<id>.hex8 or <id>.hex8 next to it.
	const std::string font = doc.get_string("font", "cf2mono8");
	const std::string dir = dir_of(path);
	std::vector<std::string> tries;
	if (font.find('/') != std::string::npos || font.find(".hex8") != std::string::npos)
		tries.push_back(dir + "/" + font);
	else
		tries = { dir + "/../third_party/" + font + "/" + font + ".hex8", dir + "/" + font + ".hex8" };
	std::string font_path;
	for (const std::string &t : tries)
		if (file_exists(t)) {
			font_path = t;
			break;
		}
	if (font_path.empty()) {
		if (err)
			*err = path + ": font '" + font + "' not found (tried " + tries[0] + ")";
		return false;
	}
	font::Font f;
	if (!f.load_hex8(font_path, err))
		return false;
	return build(doc, f, rom, err);
}

bool Language::build(const Json &doc, const font::Font &font, const std::vector<uint8_t> &rom, std::string *err)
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
	m_code = doc.get_string("language");
	m_name = doc.get_string("name", m_code);
	m_font = font;
	m_glyphs = GlyphTable();
	m_overlay.clear();
	m_remap.clear();
	m_report = Report();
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
	return true;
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
	if (std::sscanf(key.c_str(), "text.%u", &n) == 1 && key == "text." + std::to_string(n)) {
		if (n >= kTextSlots)
			return fail("no such text id");
		const uint32_t v = rom32(rom, kTextTable + 4 * n);
		if (v == 0xFFFFFFFF || v < kCart)
			return fail("empty text slot");
		src = v - kCart;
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
	} else {
		return fail("unknown key");
	}
	if (src >= rom.size())
		return fail("source outside the ROM");

	std::vector<Token> toks;
	std::string e;
	if (!parse_tags(text, toks, &e))
		return fail(e);
	Encoded enc;
	if (!encode(toks, m_font, m_glyphs, form, fixed, enc, &e))
		return fail(e);
	if (m_overlay.size() + enc.bytes.size() > kOverlayMax)
		return fail("the overlay is full (2 MiB)");
	if (!enc.missing.empty()) {
		std::string chars;
		for (char32_t c : enc.missing)
			append_utf8(chars, c);
		m_report.messages.push_back(key + ": not in the font, drawn as '?': " + chars);
	}
	const uint32_t at = kOverlayBase + uint32_t(m_overlay.size());
	m_overlay.insert(m_overlay.end(), enc.bytes.begin(), enc.bytes.end());
	m_remap[src + kCart] = at;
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
