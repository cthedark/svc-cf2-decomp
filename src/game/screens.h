// SPDX-License-Identifier: MIT
// Card list screens: the rows of the deck-building card list (and the album
// list that shares its cells).
//
// The list shows 8 rows of the cards the player owns, in a display order, one
// tab (SNK / Capcom / AC / RE) at a time. Each row has cells drawn into fixed
// tile ranges, one tile per glyph, and the screen's tilemap shows them:
//   name   tiles 0x160 + 8 * row (8 tiles)   card name (text::draw_card_name)
//   count  tiles 0x1A0 + 5 * row (5 tiles)   "in deck/owned", e.g. " 1/ 3"
//   kind   tile  0x1E0 + row                 ability kind icon (■ ● ▲ or blank)
// The screen's own record (XIZ) holds the tab's first card number at +0x44 and
// the tab at +0x46; a row's card is that first card + the card's index within
// the tab. RAM 0x64F6 + card: copies owned (bit 7 is a flag); 0x510E + card:
// copies in the deck being built; 0x64D6: the 8-byte scratch string the cells
// draw from. Evidence: docs/notes-game.md (2026-11-22).
#pragma once

#include "bus.h"
#include "regs.h"

#include <cstdint>

namespace cf2::game::screens {

constexpr uint32_t kOwned = 0x64F6;       // u8 per card: copies owned (& 0x7F)
constexpr uint32_t kInDeck = 0x510E;      // u8 per card: copies in the deck being built
constexpr uint32_t kScratch = 0x64D6;     // string buffer for the cells
constexpr uint32_t kKindGlyphs = 0x253476;  // u8 per ability kind (0-3): its icon glyph

// The list screen's record (task record XIZ) fields the cells use.
struct ListScreen {
	Ref<uint16_t> first_card;  // +0x44: first card number of the tab
	Ref<uint8_t> tab;          // +0x46
	Ref<uint16_t> rows_ptr;    // +0x30: record with the row count (+0x53)
	Ref<uint16_t> items_ptr;   // +0x32: record with the card per row (+0x12, u16 each)
	explicit ListScreen(Bus &b, uint32_t rec)
	    : first_card(b, rec + 0x44), tab(b, rec + 0x46), rows_ptr(b, rec + 0x30), items_ptr(b, rec + 0x32)
	{
	}
};

// 0x251E76: draws a page of the deck building card list for the screen
// record XIZ: clears the cell tiles, draws a row of cells for each of the next
// 8 cards of the tab the player owns (from the page's first, in display
// order), and puts the cells on the map. Where the cells go and how many tiles
// the name gets come from the layout table (layout.h, card_list.*); with the
// ROM's layout every register and byte is as the ROM routine leaves it.
void list_page(Bus &bus, Regs &r);
// 0x25253F: a page of the card album list: every card index of the tab, 8
// per page; the card number on every row, the name, copies owned and kind icon
// for the cards the player has seen (0x550E + card, bit 7). Layout:
// card_album.* (and card_list.top). ROM registers with the ROM's layout.
void album_page(Bus &bus, Regs &r);

// 0x2182B1: writes `value` (16 bits) as decimal into `buf`, right-aligned in
// `width` characters (at most 5; leading zeros as blanks), then a 0 byte.
// `big` picks the digit glyphs: 0x30-0x39 with blank 0x40 (true) or the small
// digits 0x10-0x19 with the transparent blank 0x20 (false). Returns buf + width.
uint32_t number_text(Bus &bus, uint32_t buf, uint16_t value, uint8_t width, bool big);

} // namespace cf2::game::screens
