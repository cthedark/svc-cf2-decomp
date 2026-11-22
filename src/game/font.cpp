// SPDX-License-Identifier: MIT
#include "font.h"

#include <fstream>
#include <sstream>

namespace cf2::game::font {

namespace {

int hex_digit(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

} // namespace

bool Font::parse_hex8(const std::string &text, std::string *err)
{
	m_glyphs.clear();
	std::istringstream in(text);
	std::string line;
	int line_no = 0;
	auto fail = [&](const char *what) {
		if (err)
			*err = "font line " + std::to_string(line_no) + ": " + what;
		return false;
	};
	while (std::getline(in, line)) {
		++line_no;
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		if (line.empty())
			continue;
		if (line[0] == '#') {
			const std::string tag = "# name: ";
			if (line.compare(0, tag.size(), tag) == 0)
				m_name = line.substr(tag.size());
			continue;
		}
		const size_t c1 = line.find(':');
		const size_t c2 = c1 == std::string::npos ? c1 : line.find(':', c1 + 1);
		if (c2 == std::string::npos)
			return fail("expected CODEPOINT:ADVANCE:ROWS");
		char32_t cp = 0;
		for (size_t i = 0; i < c1; ++i) {
			const int d = hex_digit(line[i]);
			if (d < 0 || i >= 6)
				return fail("bad code point");
			cp = (cp << 4) | char32_t(d);
		}
		Glyph g;
		const std::string adv = line.substr(c1 + 1, c2 - c1 - 1);
		if (adv == "4")
			g.advance = kHalf;
		else if (adv == "8")
			g.advance = kFull;
		else
			return fail("advance must be 4 or 8");
		const std::string rows = line.substr(c2 + 1);
		if (rows.size() != 16)
			return fail("16 hex digits of rows expected");
		for (int r = 0; r < 8; ++r) {
			const int hi = hex_digit(rows[size_t(2 * r)]), lo = hex_digit(rows[size_t(2 * r + 1)]);
			if (hi < 0 || lo < 0)
				return fail("bad row digit");
			g.rows[size_t(r)] = uint8_t(hi << 4 | lo);
			if (g.advance == kHalf && (g.rows[size_t(r)] & 0x0F))
				return fail("a half-width glyph must leave pixels 4-7 empty");
		}
		m_glyphs[cp] = g;
	}
	return true;
}

bool Font::load_hex8(const std::string &path, std::string *err)
{
	std::ifstream f(path, std::ios::binary);
	if (!f) {
		if (err)
			*err = "cannot open font " + path;
		return false;
	}
	std::stringstream ss;
	ss << f.rdbuf();
	if (!parse_hex8(ss.str(), err)) {
		if (err)
			*err = path + ": " + *err;
		return false;
	}
	return true;
}

const Glyph *Font::find(char32_t cp) const
{
	const auto it = m_glyphs.find(cp);
	return it == m_glyphs.end() ? nullptr : &it->second;
}

Tile render_cell(const Glyph *left, const Glyph *right)
{
	Tile t{};
	for (int r = 0; r < 8; ++r) {
		uint8_t bits = left ? left->rows[size_t(r)] : 0;
		if (right)
			bits = uint8_t(bits | (right->rows[size_t(r)] >> 4));
		uint16_t row = 0;
		for (int px = 0; px < 8; ++px) {
			const bool ink = (bits >> (7 - px)) & 1;
			row = uint16_t(row | (ink ? 3 : 1) << (14 - 2 * px));
		}
		t[size_t(2 * r)] = uint8_t(row);  // little-endian: pixels 4-7 first
		t[size_t(2 * r + 1)] = uint8_t(row >> 8);
	}
	return t;
}

} // namespace cf2::game::font
