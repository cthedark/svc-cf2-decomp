// SPDX-License-Identifier: MIT
// Tagged translation text (docs/l10n.md, "Tags") and how it is encoded into
// the game's own byte encoding (docs/formats.md, Text), so that both the
// readable renderer and ROM code that walks strings byte by byte can read a
// translation.
//
// Encoding of a translation (the overlay, l10n.h):
//   - control codes, inserts, menus and prompts: the ROM's own bytes;
//   - {g:} (a ROM font glyph): its one- or two-byte glyph code;
//   - each character: a two-byte code 03 xx-06 xx (glyph 0x300 + index in the
//     language's character table, modulo 0x400). The character itself is
//     looked up by the code's address in the overlay (Language::char_at), so
//     a language may use any number of distinct characters;
//   - {col:n}: the two-byte code 07 n (glyph 0x700 + n), {part}: 07 FF.
// ROM code that walks strings treats every 0x-xx pair as one glyph, as it does
// for the ROM's own 01 xx / 02 xx. The renderer lays the characters out when
// it draws them (l10n_layout.h), so a pack has no glyph budget.
#pragma once

#include "font.h"
#include "l10n_layout.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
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
	Part,     // {part}: the piece of a string the game builds in RAM (ram.* keys)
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

constexpr uint16_t kCharGlyphFirst = 0x300, kCharGlyphCount = 0x400;  // 03 00 - 06 FF
constexpr uint16_t kColGlyph = 0x700;    // 07 n: {col:n}, n < 0xFF
constexpr uint16_t kPartGlyph = 0x7FF;   // 07 FF: {part}
constexpr uint8_t kBlankGlyph = 0x40;    // the ROM font's opaque blank
constexpr int kMaxCol = 0xFE;

// The characters a language uses, numbered in order of first use.
class CharTable {
public:
	uint32_t index_of(char32_t c);
	char32_t at(uint32_t index) const { return index < m_chars.size() ? m_chars[index] : 0; }
	size_t size() const { return m_chars.size(); }

private:
	std::unordered_map<char32_t, uint32_t> m_index;
	std::vector<char32_t> m_chars;
};

struct Encoded {
	std::vector<uint8_t> bytes;              // the string, with its final 00
	std::vector<uint32_t> item_label_offset;  // offset of each menu item's label in `bytes`
	std::vector<std::pair<uint32_t, char32_t>> chars;  // offset in `bytes` and character of each character code
	std::vector<char32_t> missing;           // characters no font of the chain has (drawn as '?')
	int tiles = 0;                            // fixed labels: tiles the text takes (before padding)
};

enum class Form {
	Text,   // a main-table string: every tag allowed
	Plain,  // a name field or a label: characters, {g:}, {col:} and {name:player} only
	Ram,    // a string the game builds in RAM (ram.* keys): characters, {g:}, {col:}, {part}
};

// Tiles assumed for an insert when its real width is not known (the loader's
// checks, check.py, the shared test cases): the most the game's own data
// gives (an 8-glyph name, an 8-digit number).
int nominal_insert_tiles(uint8_t code);

// The pieces of each line of `toks` (split at {br} and at menu items), for
// fit(). Inserts get nominal_insert_tiles(); {part} gets `part_tiles`.
std::vector<std::vector<Piece>> lines_of(const std::vector<Token> &toks, int part_tiles = 8);

// Encodes `toks`. `fixed` > 0: the string is drawn into exactly that many
// tiles; it is padded with blanks and may not be longer. False with a message
// when it cannot be encoded (bad {col}, too long, a tag not allowed in `form`).
bool encode(const std::vector<Token> &toks, const font::Chain &f, CharTable &chars, Form form, int fixed,
            Encoded &out, std::string *err);

} // namespace cf2::game::l10n
