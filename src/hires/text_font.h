// SPDX-License-Identifier: MIT
// Hi-res fonts for the hi-res text layer (docs/upscale.md, "Hi-res text").
//
// ".hexhi" text format, one glyph per line ('#' starts a comment):
//   # name: NAME
//   # scale: S                         cell = 8S x 8S pixels per game tile
//   CODEPOINT:ADVANCE:LEFT:TOP:WIDTH:ROWS
// CODEPOINT is hex; ADVANCE (0-64) and LEFT (-32..32) are hi-res pixels from
// the pen; TOP is the cell row of the first bitmap row; WIDTH 0-32 columns.
// ROWS is the bitmap top to bottom, ceil(WIDTH / 8) * 2 hex digits per row,
// most significant bit = leftmost pixel; the row count is the length divided
// by that (empty for a blank glyph). Made by tools/l10n/font.py --hires S.
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace cf2::hires::text {

struct HiGlyph {
	int16_t advance = 0;
	int16_t left = 0;
	int16_t top = 0;
	uint8_t width = 0;
	std::vector<uint32_t> rows;  // bit 31 = leftmost pixel
	bool ink(int x, int y) const { return y >= 0 && y < int(rows.size()) && x >= 0 && x < width && (rows[size_t(y)] >> (31 - x)) & 1; }
};

class HiFont {
public:
	bool parse(const std::string &text, std::string *err);
	bool load(const std::string &path, std::string *err);
	const HiGlyph *find(char32_t cp) const;
	int scale() const { return m_scale; }
	const std::string &name() const { return m_name; }
	size_t size() const { return m_glyphs.size(); }

private:
	std::unordered_map<char32_t, HiGlyph> m_glyphs;
	std::string m_name;
	int m_scale = 2;
};

} // namespace cf2::hires::text
