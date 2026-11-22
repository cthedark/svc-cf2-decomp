// SPDX-License-Identifier: MIT
// Fonts for translations: 8x8 1-bit glyphs, each either full width (one per
// tile) or half width (two per tile), drawn into the game's 2bpp tiles in the
// ROM font's own colours (paper 1, ink 3), so draw_glyph's recolouring treats
// them like ROM glyphs. File format and font choice: docs/l10n.md.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>

namespace cf2::game::font {

constexpr int kHalf = 4, kFull = 8;  // advances: half width (two per tile) or full width

struct Glyph {
	uint8_t advance = kFull;
	std::array<uint8_t, 8> rows{};  // top to bottom; bit 7 = leftmost pixel
};

using Tile = std::array<uint8_t, 16>;  // one K2GE 2bpp character, as in character RAM

class Font {
public:
	// The ".hex8" text format: one glyph per line, "XXXX:A:RRRRRRRRRRRRRRRR" =
	// code point (hex), advance (4 or 8) and 8 rows of 2 hex digits; '#' starts
	// a comment line. Returns false with a message (naming the line) on error.
	bool parse_hex8(const std::string &text, std::string *err);
	bool load_hex8(const std::string &path, std::string *err);

	const Glyph *find(char32_t cp) const;
	size_t size() const { return m_glyphs.size(); }
	const std::string &name() const { return m_name; }  // from a "# name: ..." line

private:
	std::unordered_map<char32_t, Glyph> m_glyphs;
	std::string m_name;
};

// The tile for one cell: a full-width glyph, or up to two half-width glyphs
// side by side (left in pixels 0-3, right in 4-7). Paper colour 1, ink 3.
Tile render_cell(const Glyph *left, const Glyph *right);

} // namespace cf2::game::font
