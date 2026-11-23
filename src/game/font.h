// SPDX-License-Identifier: MIT
// Fonts for language packs: 1-bit glyphs 8 rows high and up to 16 pixels wide,
// each with its own advance (0-16 pixels), so text can be proportional. Text is
// drawn by packing glyphs side by side on a pixel strip that is cut into the
// game's 8x8 tiles (Strip below), in the ROM font's own colours (paper 1,
// ink 3), so draw_glyph's recolouring treats the tiles like ROM glyphs.
// File format ("hex8"), fallback chains and font choice: docs/l10n.md (Fonts).
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace cf2::game::font {

constexpr int kHalf = 4, kFull = 8;    // the advances CF2 Mono 8 uses
constexpr int kMaxAdvance = 16;        // pixels
constexpr int kMaxWidth = 16;          // bitmap pixels per row

struct Glyph {
	uint8_t advance = kFull;  // pen movement in pixels (0 = a combining mark)
	int8_t left = 0;          // bitmap's left edge relative to the pen (-8..8)
	uint8_t width = 8;        // bitmap pixels per row actually used (0-16)
	std::array<uint16_t, 8> rows{};  // top to bottom; bit 15 = the bitmap's leftmost pixel
};

using Tile = std::array<uint8_t, 16>;  // one K2GE 2bpp character, as in character RAM

class Font {
public:
	// The ".hex8" text format, one glyph per line ('#' starts a comment):
	//   CODEPOINT:ADVANCE:ROWS          ROWS = 8 rows of 2 hex digits (8 px, bit 7 leftmost), left 0
	//   CODEPOINT:ADVANCE:LEFT:ROWS     ROWS = 8 rows of 4 hex digits (16 px, bit 15 leftmost)
	// CODEPOINT is hex, ADVANCE 0-16 pixels, LEFT -8..8. "# name: ..." names the
	// font. Returns false with a message naming the line on error.
	bool parse_hex8(const std::string &text, std::string *err);
	bool load_hex8(const std::string &path, std::string *err);

	const Glyph *find(char32_t cp) const;
	size_t size() const { return m_glyphs.size(); }
	const std::string &name() const { return m_name; }  // from a "# name: ..." line

private:
	std::unordered_map<char32_t, Glyph> m_glyphs;
	std::string m_name;
};

// A fallback chain: a character is taken from the first font that has it; one
// that none has is drawn as the first font's '?' (or blank).
class Chain {
public:
	void add(const Font &f) { m_fonts.push_back(f); }
	bool empty() const { return m_fonts.empty(); }
	const std::vector<Font> &fonts() const { return m_fonts; }
	// The glyph for `cp`, or nullptr when no font has it.
	const Glyph *find(char32_t cp) const;
	// The glyph `cp` is drawn with: its own, else '?', else a blank 8-px glyph.
	const Glyph &glyph_or_fallback(char32_t cp) const;

private:
	std::vector<Font> m_fonts;
};

// The tile for one cell of the old half/full-width scheme: a glyph, or two
// glyphs side by side (left at pixel 0, right at pixel 4). Paper 1, ink 3.
Tile render_cell(const Glyph *left, const Glyph *right);
// The tile for 8 pixels of a strip row set (bit 7 = leftmost pixel).
Tile tile_of(const std::array<uint8_t, 8> &rows);

// A pixel strip for packing glyphs: the pen moves right by each glyph's
// advance; whole 8-pixel cells that the pen has left are handed out as tiles.
// One cell behind the pen is kept open so a combining mark with a negative
// `left` can still reach it.
class Strip {
public:
	// Draws `g` at the pen and moves the pen. Cells that are complete and
	// more than one cell behind the pen are appended to `out`.
	void draw(const Glyph &g, std::vector<Tile> &out);
	// Moves the pen without drawing (a space).
	void skip(int px, std::vector<Tile> &out);
	// Hands out every cell the pen has touched (the last one partly filled)
	// and starts again at pixel 0 of a new cell.
	void flush(std::vector<Tile> &out);
	int pen() const { return m_pen; }  // pixels from the left of the oldest open cell
	bool empty() const { return m_pen == 0 && !m_ink; }

private:
	std::array<uint64_t, 8> m_rows{};  // bit 63 = the leftmost pixel of the oldest open cell
	int m_pen = 0;
	bool m_ink = false;
	void emit_ready(std::vector<Tile> &out, int keep_cells);
	void emit_one(std::vector<Tile> &out);
};

} // namespace cf2::game::font
