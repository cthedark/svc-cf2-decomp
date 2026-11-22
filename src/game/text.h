// SPDX-License-Identifier: MIT
// Text: the main string table, the text encoding and the tile text renderer.
//
// How CF2 draws text: every character is one 8x8 tile. A text area is a run
// of consecutive tile numbers in character RAM (0xA000 + 16 * tile), laid out
// row by row on a scroll plane, so the renderer only writes tile patterns: it
// copies each glyph of the ROM font into the next tile, recoloured. The
// tilemap that shows the area is set up once by the window code.
//
// Encoding, glyphs and control codes: docs/formats.md (Text). Evidence:
// docs/notes-game.md.
//
// Localisation hook points (not built yet; see docs/notes-game.md):
//   1. string_address(): text id -> bytes. A language pack can map ids to
//      strings of its own instead of the ROM table.
//   2. TextReader: the byte stream -> token decoder. Another encoding (UTF-8
//      mapped to glyphs of a new font) plugs in here.
//   3. GlyphSource / draw_glyph(): glyph number -> 2bpp tile. A Latin/Hangul
//      font with more than 752 glyphs plugs in here.
//   4. The inserted names (player/opponent names, card names, ability names,
//      numbers) all go through insert_text(), so they follow 1-3.
#pragma once

#include "bus.h"
#include "regs.h"

#include <cstdint>

namespace cf2::game::text {

// --- string table ----------------------------------------------------------

constexpr uint32_t kStringTable = 0x2E0000;  // 6250 u32 CPU pointers, indexed by text id
constexpr uint32_t kNoString = 0xFFFFFFFF;    // an empty slot

// Text ids of the string groups the insert codes use (docs/formats.md).
constexpr uint16_t kIdsInsert16 = 3300;  // control 0x16: string 3300 + argument
constexpr uint16_t kIdsInsert17 = 3400;  // control 0x17: string 3400 + argument
constexpr uint16_t kIdsSpeaker = 3000;   // story character names (speaker of a 08 xx line)

// CPU address of the string with text id `id` (kNoString for an empty slot).
// Hook point 1.
uint32_t string_address(Bus &bus, uint16_t id);

// --- encoding ----------------------------------------------------------------

enum Code : uint8_t {
	END = 0x00,
	PAGE1 = 0x01,          // 01..07 xx: two-byte glyph (page << 8) | xx
	PAGE_LAST = 0x07,
	SPEAKER = 0x08,        // 08 xx: a dialogue line spoken by character xx
	CHOICE2 = 0x09,        // the next 2 lines are choices
	CHOICE3 = 0x0A,        // the next 3 lines are choices
	NEWLINE = 0x0B,
	YES_NO = 0x0C,         // yes/no prompt, cursor on yes
	YES_NO_DEFAULT_NO = 0x0D,
	MENU = 0x0E,           // a menu record follows
	INSERT_FIRST = 0x10,   // 10..1F: insert something (see Insert)
	INSERT_LAST = 0x1F,
	FIRST_GLYPH = 0x20,    // 20..FF: one-byte glyph
};

// What an insert code (0x10-0x1F) puts into the text. The arguments come from
// the caller's argument list (TextArgs), not from the string.
enum class Insert : uint8_t {
	PlayerName = 0x10,     // the 8-byte name at RAM 0x42C0
	OpponentName = 0x11,   // the 8-byte name at RAM 0x42C8
	CardName = 0x12,       // name of the card numbered by the argument
	CardAbility = 0x13,    // ability name of that card
	RamString = 0x14,      // string at the RAM address given by the argument
	String = 0x15,         // main-table string id = argument
	String3300 = 0x16,     // id 3300 + (argument & 0xFF)
	String3400 = 0x17,     // id 3400 + (argument & 0xFF)
	Number = 0x18,         // argument as a decimal number
	Number24 = 0x19,       // two arguments (low word, high word): a 24-bit decimal number
};

// --- glyphs ------------------------------------------------------------------

constexpr uint32_t kFontGlyphs = 0x28D00C;  // glyph n = 16 bytes at kFontGlyphs + 16n
constexpr uint32_t kCharRam = 0xA000;       // tile t = 16 bytes at kCharRam + 16t

// Colours for drawing a glyph: font pixels of colour 2-3 (ink) become `ink`,
// pixels of colour 0-1 (paper) become `paper`. Both are 2-bit palette indices.
// The font's own colours are paper 1, ink 3, which draw unchanged.
struct Colours {
	uint8_t paper;
	uint8_t ink;
};

// Draws glyph `glyph` into the 16-byte tile pattern at `dest`. Hook point 3.
void draw_glyph(Bus &bus, uint32_t dest, uint16_t glyph, Colours colours);
// CPU address of glyph `glyph`'s 16 bytes in the ROM font.
uint32_t glyph_address(uint16_t glyph);

// --- the argument list the insert codes read -----------------------------------

// RAM 0x4118-0x415F: a ring of 8 argument words that callers fill before
// drawing text that has insert codes in it.
struct TextArgs {
	static constexpr uint32_t kRing = 0x4140;  // 8 words
	Ref<uint16_t> read_offset;  // 0x4118: byte offset of the next argument in the ring (0-14)
	Ref<uint8_t> count;         // 0x411C: arguments left

	explicit TextArgs(Bus &b) : read_offset(b, 0x4118), count(b, 0x411C), m_bus(b) {}

	// Takes the next argument; false when none is left.
	bool next(uint16_t &value);

private:
	Bus &m_bus;
};

} // namespace cf2::game::text
