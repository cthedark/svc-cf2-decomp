// SPDX-License-Identifier: MIT
// Tagged translation text (docs/l10n.md, "Tags") and how it is laid out and
// encoded into the game's own byte encoding (docs/formats.md, Text), so that
// both the readable renderer and ROM code that walks strings byte by byte can
// read a translation.
//
// Layout rule (the same as tools/l10n/cf2text.py layout()): a full-width
// glyph takes one tile; half-width glyphs pair up, two per tile; a lone
// half-width glyph before a tag, a full-width glyph or the end of a line
// takes a tile of its own. Each distinct tile ("cell") gets a glyph number
// 0x300-0x7FF (two-byte codes 03 xx-07 xx; the ROM font ends at 0x2EF); an
// empty cell is the ROM's blank glyph 0x40.
#pragma once

#include "font.h"

#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace cf2::game::l10n {

enum class Tok : uint8_t {
	Text,     // characters, laid out by the font
	Glyph,    // {g:name} / {g:0x1E5}: one ROM font glyph
	Br,       // {br} or a newline: 0B
	Speaker,  // {speaker:n}: 08 n
	Choice2,  // {choice2}: 09
	Choice3,  // {choice3}: 0A
	YesNo,    // {yesno} / {yesno:no}: 0C / 0D
	Menu,     // {menu:count,cursor,c}: 0E count cursor c 0B
	Item,     // {item:x,y,up,down,left,right}: a menu item; its label runs to the next item
	Insert,   // {name:player} ... {num:24}: 10-19
	Code,     // {code:XX}: any other control byte
	Col,      // {col:n}: blank tiles up to tile column n of the line
};

struct Token {
	Tok kind = Tok::Text;
	std::u32string text;   // Text
	uint16_t value = 0;    // Glyph number, Speaker, Insert/Code byte, Col, YesNo (1 = cursor on no)
	uint8_t v[6] = {};     // Menu (3 values), Item (6 values)
};

// Parses tagged text. {{ and }} are literal braces. False with a message on
// an unknown or malformed tag.
bool parse_tags(const std::string &utf8, std::vector<Token> &out, std::string *err);

// Glyph names usable in {g:name} (from config/charmap.tbl; tools/l10n/test_l10n.py
// checks this table against it). Returns -1 for an unknown name.
int glyph_by_name(const std::string &name);

constexpr uint16_t kLangGlyphFirst = 0x300, kLangGlyphCount = 0x500;
constexpr uint8_t kBlankGlyph = 0x40;

// Hands out glyph numbers for font cells and keeps their tiles.
class GlyphTable {
public:
	// Glyph number for the cell (left, right) of `font`, or 0 when the table is
	// full. right = 0 for a full-width glyph or a lone half-width one.
	uint16_t glyph_for(const font::Font &f, char32_t left, char32_t right);
	const font::Tile *tile(uint16_t glyph) const;
	size_t size() const { return m_tiles.size(); }

private:
	std::map<std::pair<char32_t, char32_t>, uint16_t> m_index;
	std::vector<font::Tile> m_tiles;
};

struct Encoded {
	std::vector<uint8_t> bytes;              // the string, with its final 00
	std::vector<uint32_t> item_label_offset;  // offset of each menu item's label in `bytes`
	std::vector<char32_t> missing;           // characters the font lacks (drawn as '?')
	int tiles = 0;                            // tiles of the whole string (fixed-width labels)
};

enum class Form {
	Text,   // a main-table string: every tag allowed
	Plain,  // a name field or a label: characters, {g:} and {name:player} only
};

// Lays out and encodes `toks`. `fixed` > 0: the string is drawn into exactly
// that many tiles; it is padded with blanks and may not be longer. False with
// a message when it cannot be encoded (glyph table full, bad {col}, too long,
// a tag not allowed in `form`).
bool encode(const std::vector<Token> &toks, const font::Font &f, GlyphTable &glyphs, Form form, int fixed,
            Encoded &out, std::string *err);

} // namespace cf2::game::l10n
