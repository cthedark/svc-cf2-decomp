// SPDX-License-Identifier: MIT
#include "font.h"

#include <cstdlib>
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

bool parse_int(const std::string &s, int lo, int hi, int &out)
{
	if (s.empty())
		return false;
	char *end = nullptr;
	const long v = std::strtol(s.c_str(), &end, 10);
	if (*end || v < lo || v > hi)
		return false;
	out = int(v);
	return true;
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
		std::vector<std::string> f;
		for (size_t p = 0;;) {
			const size_t q = line.find(':', p);
			f.push_back(line.substr(p, q == std::string::npos ? std::string::npos : q - p));
			if (q == std::string::npos)
				break;
			p = q + 1;
		}
		if (f.size() != 3 && f.size() != 4)
			return fail("expected CODEPOINT:ADVANCE:ROWS or CODEPOINT:ADVANCE:LEFT:ROWS");
		char32_t cp = 0;
		if (f[0].empty() || f[0].size() > 6)
			return fail("bad code point");
		for (char ch : f[0]) {
			const int d = hex_digit(ch);
			if (d < 0)
				return fail("bad code point");
			cp = (cp << 4) | char32_t(d);
		}
		Glyph g;
		int adv = 0, left = 0;
		if (!parse_int(f[1], 0, kMaxAdvance, adv))
			return fail("advance must be 0-16");
		g.advance = uint8_t(adv);
		const bool wide = f.size() == 4;
		if (wide && !parse_int(f[2], -8, 8, left))
			return fail("left must be -8..8");
		g.left = int8_t(left);
		const std::string &rows = f.back();
		const size_t digits = wide ? 4 : 2;
		if (rows.size() != 8 * digits)
			return fail(wide ? "32 hex digits of rows expected" : "16 hex digits of rows expected");
		uint16_t any = 0;
		for (int r = 0; r < 8; ++r) {
			uint16_t v = 0;
			for (size_t k = 0; k < digits; ++k) {
				const int d = hex_digit(rows[size_t(r) * digits + k]);
				if (d < 0)
					return fail("bad row digit");
				v = uint16_t(v << 4 | d);
			}
			if (!wide)
				v = uint16_t(v << 8);
			g.rows[size_t(r)] = v;
			any |= v;
		}
		int width = 0;
		for (int b = 0; b < 16; ++b)
			if (any & (0x8000 >> b))
				width = b + 1;
		g.width = uint8_t(wide ? width : (width > 8 ? 8 : (width ? width : 0)));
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

const Glyph *Chain::find(char32_t cp) const
{
	for (const Font &f : m_fonts)
		if (const Glyph *g = f.find(cp))
			return g;
	return nullptr;
}

const Glyph &Chain::glyph_or_fallback(char32_t cp) const
{
	if (const Glyph *g = find(cp))
		return *g;
	if (const Glyph *q = find(U'?'))
		return *q;
	static const Glyph blank;
	return blank;
}

Tile tile_of(const std::array<uint8_t, 8> &rows)
{
	Tile t{};
	for (int r = 0; r < 8; ++r) {
		const uint8_t bits = rows[size_t(r)];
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

Tile render_cell(const Glyph *left, const Glyph *right)
{
	std::array<uint8_t, 8> rows{};
	for (int r = 0; r < 8; ++r) {
		uint8_t bits = left ? uint8_t(left->rows[size_t(r)] >> 8) : 0;
		if (right)
			bits = uint8_t(bits | (right->rows[size_t(r)] >> 12));
		rows[size_t(r)] = bits;
	}
	return tile_of(rows);
}

void Strip::emit_one(std::vector<Tile> &out)
{
	std::array<uint8_t, 8> rows{};
	for (int r = 0; r < 8; ++r) {
		rows[size_t(r)] = uint8_t(m_rows[size_t(r)] >> 56);
		m_rows[size_t(r)] <<= 8;
	}
	out.push_back(tile_of(rows));
	m_pen -= 8;
}

void Strip::emit_ready(std::vector<Tile> &out, int keep_cells)
{
	while (m_pen >= 8 * (keep_cells + 1))
		emit_one(out);
}

void Strip::draw(const Glyph &g, std::vector<Tile> &out)
{
	const int x = m_pen + g.left;
	for (int r = 0; r < 8; ++r) {
		const uint64_t bits = uint64_t(g.rows[size_t(r)]) << 48;  // bitmap pixel 0 at bit 63
		if (!bits)
			continue;
		if (x >= 0)
			m_rows[size_t(r)] |= bits >> x;
		else
			m_rows[size_t(r)] |= bits << -x;  // the part left of the strip is lost
		m_ink = true;
	}
	m_pen += g.advance;
	emit_ready(out, 1);
}

void Strip::skip(int px, std::vector<Tile> &out)
{
	m_pen += px;
	emit_ready(out, 1);
}

void Strip::flush(std::vector<Tile> &out)
{
	while (m_pen > 0)
		emit_one(out);
	m_rows = {};
	m_pen = 0;
	m_ink = false;
}

} // namespace cf2::game::font
