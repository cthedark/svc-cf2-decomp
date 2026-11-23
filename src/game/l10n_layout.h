// SPDX-License-Identifier: MIT
// Line layout for language packs: where a line of translated text breaks into
// rows and how many tiles each row takes. The same rules are in
// tools/l10n/cf2text.py (fit()); both run the cases in
// tools/l10n/testdata/fit_vectors.json. The rules are in docs/l10n.md
// ("Room and line breaking").
//
// A line is a list of pieces (one hard line: no {br} inside):
//   Char   a character of the pack font; it moves the pen by its advance
//   Space  U+0020: a break opportunity; dropped where a line breaks
//   Zwsp   U+200B: a break opportunity of no width (for scripts without spaces)
//   Tiles  something drawn in whole tiles (a ROM glyph {g:}, an inserted name
//          or number): starts on a tile boundary and takes `tiles` tiles
//   Col    {col:n}: blank tiles up to tile column n
// Pixels pack across tiles; a row takes ceil(pixels / 8) tiles.
#pragma once

#include "font.h"

#include <cstdint>
#include <vector>

namespace cf2::game::l10n {

struct Piece {
	enum Kind : uint8_t { Char, Space, Zwsp, Tiles, Col };
	Kind kind = Char;
	char32_t cp = 0;    // Char, Space
	int tiles = 0;      // Tiles: width in tiles; Col: the column
	uint32_t pos = 0;   // the caller's position of the piece (a byte address), for resuming there
	uint16_t what = 0;  // Tiles, for the renderer: a ROM glyph number, kInsertPiece | code, or kPartPiece
};
constexpr uint16_t kInsertPiece = 0x1000, kPartPiece = 0x2000;

// One row: pieces [begin, end) are drawn on it. Spaces dropped at a break
// belong to no row.
struct Row {
	size_t begin = 0, end = 0;
	int tiles = 0;
};

enum class Mode {
	Wrap,  // break into rows of at most `room` tiles (word wrap; per character for CJK)
	Clip,  // one row; pieces that do not fit are left out (names, labels)
};

struct Fit {
	std::vector<Row> rows;
	bool clipped = false;  // Clip: some pieces did not fit
	bool overlong = false; // Wrap: a piece wider than a whole row (it overflows its row)
};

// Lays out `line` starting `start_tiles` tiles into its first row (Wrap: the
// first row has room - start_tiles left).
Fit fit(const std::vector<Piece> &line, const font::Chain &f, int room, Mode mode, int start_tiles = 0);

// Tiles `line` takes on one row with no limit.
int measure(const std::vector<Piece> &line, const font::Chain &f);

// Break classes (shared with cf2text.py).
bool is_cjk(char32_t c);              // ideographs, kana, CJK punctuation, fullwidth forms
bool no_break_before(char32_t c);     // closing punctuation, small kana, prolonged sound mark
bool no_break_after(char32_t c);      // opening brackets
// A break opportunity between two adjacent pieces with no space between them.
bool break_between(const Piece &a, const Piece &b, const font::Chain &f);

} // namespace cf2::game::l10n
