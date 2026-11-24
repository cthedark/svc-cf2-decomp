// SPDX-License-Identifier: MIT
// The name entry screen with a language pack, and names the player typed.
//
// The ROM screen (routines_names.cpp has the readable ROM routines): three
// pages of 4 rows of 17 cells (hiragana, katakana, ABC) drawn from tile 0x98,
// the "next page / previous page / end" line at tile 0xF0, the name being
// entered in RAM 0x6516 (10 bytes + 00) drawn from tile 0x88. Evidence:
// docs/notes-gfx.md ("Name entry"), docs/notes-game.md (names worker).
//
// With a pack that has a "name_entry" object (name_entry.h, docs/l10n.md):
//   - the grid and the page line come from the pack's pages, drawn with its
//     fonts one character per cell (the ROM's cursor still moves over 4 x 17
//     cells; an empty cell enters nothing);
//   - a selected cell is typed with name_entry::Editor (Hangul composes) and
//     stored with the pack's codes (name_entry.h, "Storage"), at most the
//     mode's byte limit (5, 10, 4, 5);
//   - the editor's cursor field (+0x50) counts tiles drawn, not bytes, so the
//     ROM cursor code puts the cursor after the drawn name;
//   - the player's name at RAM 0x42C0 gets a tag byte at 0x42C6 (Pack::tag),
//     so the text renderer draws it with the pack's characters only when it
//     was typed with this pack (typed()); any other name keeps the ROM glyphs.
#pragma once

#include "bus.h"
#include "name_entry.h"
#include "text_render.h"

#include <cstdint>
#include <string>
#include <vector>

namespace cf2::game::names {

constexpr uint32_t kBuffer = 0x6516;     // the name being entered: 10 bytes + 00
constexpr size_t kBufferSize = 10;
constexpr uint32_t kPlayerName = 0x42C0; // 5 bytes, 00 at 0x42C5 (saved; 0x42C8 is the opponent's)
constexpr size_t kPlayerNameSize = 5;
constexpr uint32_t kPlayerTag = 0x42C6;  // 0 from the ROM (0x206B24); the pack's tag (Pack::tag)
constexpr uint32_t kDecks = 0x56BC;      // deck records, 0x80 bytes each (0x2518A2)
constexpr uint32_t kDeckStride = 0x80;
constexpr uint32_t kDeckName = 2;        // the deck's name: 10 bytes at +2 (0x24A5E7)
constexpr int kDeckCount = 16;           // guess: records looked at for names (0x56BC + 16 * 0x80 = 0x5EBC)

constexpr uint16_t kGridTile = 0x98;     // 68 tiles: 4 rows of 17
// (wave 8) A pack grid of 18-19 columns: cell (row, 17 + k) in tile 0xDC + 2 row + k
// (0xDC-0xEF are unused on the screen: tools/game/tiles_used.py over name_entry_rom
// frames 720-2000), on plane 1 at map cell (1 + column, 4 + 2 row) as the ROM's.
constexpr uint16_t kWideTile = 0xDC;
constexpr int kWideCols = 2;
constexpr int kGridX = 1, kGridY = 4;
constexpr uint16_t kLabelTile = 0xF0;    // 16 tiles: labels at columns 0, 6, 12
constexpr uint16_t kBufferTile = 0x88;   // 10 tiles
constexpr uint32_t kPageStrings[3] = { 0x247A56, 0x247B3C, 0x247C22 };  // the ROM pages (0x2479F8)
constexpr uint16_t kLabelText = 0x13;    // text ids 19-21: the page line of page 0-2

// The active language's name entry, or nullptr (the ROM's screen).
const name_entry::Pack *pack();

// --- the screen with a pack ------------------------------------------------------

// Page `page` of the pack's grid into tiles 0x98-0xDB (empty cells blank).
void draw_grid(Bus &bus, const name_entry::Pack &p, int page);
// The page line of page `page` into tiles 0xF0-0xFF: the next page's label
// at column 0, the previous page's at column 6, the end label at column 12.
void draw_labels(Bus &bus, const name_entry::Pack &p, int page);
// For text::draw_text: the ROM draws page 0 and its page line when the
// screen opens (display list 0x247A48, text 19 at 0x2478B5). With a pack
// those draws are the pack's; true when `src` was one of them.
bool draw_text_hook(Bus &bus, uint32_t src, text::TextArea &area, text::TextResult &out);

// The name in the entry buffer as characters ("" when it does not decode
// with the pack, e.g. a ROM name: the first edit then starts afresh).
std::u32string buffer_text(Bus &bus, const name_entry::Pack &p);
// Writes `bytes` (at most 10) into the buffer, 00-filled to its end.
void write_buffer(Bus &bus, const std::vector<uint8_t> &bytes);
// Types `c` into the buffer, at most `max` bytes. When the name is full the
// last character is replaced, as the ROM does. False when nothing changed.
bool type(Bus &bus, const name_entry::Pack &p, char32_t c, size_t max);
// Takes back the last character (one jamo of a Hangul syllable).
void erase(Bus &bus, const name_entry::Pack &p, size_t max);
// Tiles the buffer's name takes when drawn (at most 10).
int buffer_tiles(Bus &bus, const name_entry::Pack &p);
// The default name: the translation of the ROM string at `rom_string` (a
// speaker name) if the pack can store it in `max` bytes, else empty.
void default_name(Bus &bus, const name_entry::Pack &p, uint32_t rom_string, size_t max);
// Marks the player's name (RAM 0x42C0) as typed with the pack.
void tag_player(Bus &bus, const name_entry::Pack &p);

// --- names everywhere -------------------------------------------------------------

constexpr uint32_t kDeckLabel = 0x64D6;  // a deck's name + "デッキ" (0x248FD5 builds it)

// For the text renderer: when `src` is a name the player typed with the
// active pack (the entry buffer, the player's name with its tag, a deck
// name, the deck label's name part), its characters, `tail` = where bytes
// to draw with the ROM's glyphs follow (the 00 for a plain name) and `end` =
// the address after the 00. False otherwise (all bytes in the ROM's glyphs).
bool typed(Bus &bus, uint32_t src, std::u32string &chars, uint32_t &tail, uint32_t &end);

} // namespace cf2::game::names
