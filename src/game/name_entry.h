// SPDX-License-Identifier: MIT
// Name entry for language packs: the character grid a pack defines, the editing
// rules (append, delete, compose) and how a name is stored in the game's own
// name fields so saves stay valid with or without the pack.
// Design and the ROM screen it is meant to replace: docs/text-graphics.md
// ("Name entry"); evidence: docs/notes-gfx.md.
//
// Storage (the field is the game's: 5 bytes for the player's name at RAM
// 0x42C0, up to 10 for a deck name; no 0x00 inside, 0x00 ends it):
//   - A character the ROM font has as a single byte keeps the ROM byte:
//     A-Z 0x41-0x5A, 0-9 0x30-0x39, space 0x40, ! % & ' ( ) + , - . / : ?
//     So a Latin-capitals name is the same bytes as the game's own ABC page.
//   - Any other character gets a pack name code from the "pack range"
//     0x60-0xFF, the bytes the ROM font draws as kana:
//       one byte 0x60 + i for the i-th such character of the alphabet
//       (compose "none": up to 160 characters), or, with compose "hangul",
//       a Hangul syllable s (0-11171 from U+AC00) as two bytes
//       0x60 + s / 160, 0x60 + s % 160 (lead bytes 0x60-0xA5) and the other
//       characters as one byte from 0xA6 up (up to 90).
//   Without the pack such a name still loads and plays: every byte is a valid
//   ROM glyph, so it shows as kana (meaningless, never broken).
#pragma once

#include "l10n_json.h"

#include <cstdint>
#include <string>
#include <vector>

namespace cf2::game::name_entry {

constexpr uint8_t kPackFirst = 0x60;      // first byte of the pack range
constexpr int kPackCodes = 160;           // 0x60-0xFF
constexpr int kHangulLeads = 70;          // lead bytes 0x60-0xA5 (11172 syllables)

enum class Compose { None, Hangul };

// One page of the grid: a label (shown on the page switch) and rows of cells.
// An empty cell is U+0000 (nothing to select there).
struct Page {
	std::u32string label;
	std::vector<std::u32string> rows;
};

class Alphabet {
public:
	// The "name_entry" object of a language file:
	//   {"pages": [{"label": "ABC", "rows": ["ABCDEFGHIJ", "KLMNOPQRST", ...]}, ...],
	//    "compose": "none" | "hangul"}
	// In a row string each code point is a cell and a space is an empty cell;
	// "\u2423" (OPEN BOX) is a cell that enters a space. With "hangul", cells
	// may be compatibility jamo (U+3131-U+3163): they compose into syllables.
	bool parse(const l10n::Json &obj, std::string *err);

	const std::vector<Page> &pages() const { return m_pages; }
	Compose compose() const { return m_compose; }

	// Stored bytes of one character (empty if the alphabet cannot store it).
	std::vector<uint8_t> encode_char(char32_t c) const;
	// Stored bytes of a whole name; false when a character cannot be stored or
	// the result is longer than `max_bytes`.
	bool encode(const std::u32string &name, size_t max_bytes, std::vector<uint8_t> &out) const;
	// The characters of stored bytes (up to a 0x00). Bytes this alphabet does
	// not define decode as U+FFFD.
	std::u32string decode(const uint8_t *bytes, size_t n) const;

private:
	std::vector<Page> m_pages;
	Compose m_compose = Compose::None;
	std::u32string m_extra;  // characters with one-byte pack codes, in code order
};

// The ROM byte of a character the ROM font has as a single byte, or 0.
uint8_t rom_byte(char32_t c);

// Editing state of one entry: the characters entered so far and, with Hangul,
// the syllable being composed from jamo.
class Editor {
public:
	Editor(const Alphabet &alphabet, size_t max_bytes) : m_abc(alphabet), m_max(max_bytes) {}

	// Starts from a name already entered (decoded from its stored bytes): a
	// Hangul syllable becomes the jamo keys that type it, so erase() takes
	// back its last jamo and a following vowel can still take its final.
	void set_text(const std::u32string &text);

	// Selects a grid cell's character: appends it, or with Hangul composes a
	// jamo into the last syllable. False (and nothing changes) when the name
	// would not fit or the character cannot be stored.
	bool type(char32_t c);
	// Removes the last character; with Hangul, the last jamo of the last syllable.
	void erase();
	const std::u32string &text() const { return m_text; }
	std::vector<uint8_t> bytes() const;

private:
	const Alphabet &m_abc;
	size_t m_max;
	std::u32string m_text;
	// Every cell typed, in order: m_text is made from it, so erase() takes
	// back one cell (one jamo of a Hangul syllable) at a time.
	std::u32string m_keys;
	bool fits(const std::u32string &keys) const;
};

// A language pack's name entry screen (the "name_entry" object of a language
// file, docs/l10n.md): the alphabet laid onto a grid of 4 rows of 17 cells per
// page (the ROM's), or of up to 19 when a row is longer (wave 8: the readable
// grid cursor, cursor.h; columns 17 and 18 in tiles names::kWideTile..), and
// the label of the "end" key.
constexpr int kGridRows = 4, kGridCols = 17, kMaxGridCols = 19;
struct Pack {
	Alphabet alphabet;
	std::u32string end_label = U"END";
	// Checks of the grid's size on top of Alphabet::parse (at most 4 rows of at
	// most 19 cells per page).
	bool parse(const l10n::Json &obj, std::string *err);
	// The grid's columns: 17 (the ROM's), or the longest row when that is longer.
	int cols() const;
	// The character of cell `cell` (row * cols() + column) of page `page`; 0 = empty.
	char32_t cell(int page, int cell) const;
	int page_count() const { return int(alphabet.pages().size()); }
	// A byte that tells this pack's names from other bytes in the player's
	// name record (RAM 0x42C6, docs/l10n.md "Name entry"): never 0, and it
	// depends on the alphabet and on the name's own bytes, so a name typed
	// again without the pack (or with another pack) no longer matches.
	uint8_t tag(const uint8_t *name, size_t n) const;
};

// Unicode Hangul helpers (exposed for tests).
bool is_jamo(char32_t c);           // compatibility jamo U+3131-U+3163
// The jamo keys that type syllable or character `c` (itself when it is not a
// syllable): initial, vowel (two keys for a double vowel), final (two for a
// double final).
std::u32string decompose_hangul(char32_t c);
// Composes a jamo sequence (initial, medial, final, as typed) into text: the
// standard two-set keyboard rules (a final consonant moves to the next
// syllable when a vowel follows; double finals and double vowels combine).
std::u32string compose_hangul(const std::u32string &jamo);

} // namespace cf2::game::name_entry
