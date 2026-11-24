// SPDX-License-Identifier: MIT
// Card list screens: the rows of the deck-building card list (and the album
// list that shares its cells).
//
// The list shows 8 rows of the cards the player owns, in a display order, one
// tab (SNK / Capcom / AC / RE) at a time. Each row has cells drawn into tile
// ranges, one tile per glyph, and the screen's tilemap shows them (the ROM's
// tiles; a layout with wider names moves them, see kListCountTilesMoved):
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
constexpr uint32_t kSeen = 0x550E;        // u8 per card: bit 7 = seen (album), & 0x7F = copies owned

// Cell tiles of the list pages. The ROM's: names at 0x160 + 8 * row, counts at
// 0x1A0 + 5 * row (album: 2 * row), kind icons at 0x1E0 + row, album numbers at
// 0x140 + 4 * row. A layout with more than 8 name tiles per row moves the counts
// to tiles that screen leaves unused (deck list 0x134-0x15F, album
// 0x114-0x13F; frames of deck_save viewed and their maps and sprites read,
// docs/notes-game.md wave 6), so the names can take 0x160-0x1DF: 16 per row.
constexpr uint16_t kNameTiles = 0x160, kCountTiles = 0x1A0, kKindTiles = 0x1E0;
constexpr uint16_t kListCountTilesMoved = 0x134, kAlbumCountTilesMoved = 0x120;
constexpr uint8_t kMaxNameTiles = 16;
constexpr uint8_t kRows = 8, kCountWidth = 5, kAlbumCountWidth = 2;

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

// 0x2067D5 (WA = glyph) / 0x2067D8 (glyph 0x40): H copies of `glyph` into the
// tiles from BC; leaves H = 0, every other register as it was. `tile_cost`:
// states charged per tile.
void fill_glyph(Bus &bus, Regs &r, uint16_t glyph, int tile_cost);
// 0x200919 run on one opcode-8 record without text (the ROM's at `record`):
// tiles `entry..` on the map at cell (x, y), `cols` per row. XIY is left past
// the record as the ROM leaves it; every other register but F is kept.
void put_panel(Bus &bus, Regs &r, uint8_t flags, uint8_t x, uint8_t y, uint8_t cols, uint8_t tiles, uint16_t entry,
               uint32_t record);

// 0x251F44: one tick of the deck list's count mode (task step 0x2491AD):
// LEFT/RIGHT changes the copies of the card under the cursor in the deck
// (0..3, at most the copies owned, while the deck has room), A sets the count
// kept at +0x51, B is checked by the caller; the cursor's row blinks (17 ticks
// drawn, 17 blank: +0x0E timer, +0x0F blank phase). The row's cells use the
// layout's tiles (card_list.name.tiles), as list_page draws them.
void count_step(Bus &bus, Regs &r);

// 0x252C64 (wave 7): a page of the card shop / trade machine list: 5 rows of the
// tab's owned cards, in display order, from the page's first (set-up 0x2529B1
// with E = 5). Cells as the deck list's (names 0x160 + n * row, counts 0x1A0 +
// 5 * row, kinds 0x1E0 + row); the count cell is "chosen/owned" (0x2529E7) or,
// in the trade machine's modes 7 and 8 (+0x41), copies owned (0x252C2B, 2
// tiles at 0x1A0 + 2 * row). Layout: card_shop.* (layout_cards.h). ROM
// registers with the ROM's layout.
void shop_page(Bus &bus, Regs &r);
// 0x252DE3 / 0x252DE9: the shared tail of the shop list's two count steps
// (0x252D66, 0x252E81): the cursor's row blinks (drawn while +0x0F = 0, blank
// while 1; redrawn when the timer +0x0E is 0, or always from 0x252DE9), then the
// timer counts to 0x10 and flips +0x0F. The row's name uses card_shop.name.tiles.
void shop_blink(Bus &bus, Regs &r, bool redraw);

// (wave 8) The card gift list (DECK WORK -> カードをあげる -> CARD CHOICE:
// choosing the cards to give, at most 6 kinds; callers 0x24A9E3-0x24ABC2).
// 0x2526F3: a page of 8 rows like the deck list's (set-up 0x2529B1 with E = 8,
// the deck list's map records 0x251F1A-0x251F43, so the layout is card_list.*),
// the count cell "chosen/owned" (0x2529E7). ROM registers with the ROM's layout.
void gift_page(Bus &bus, Regs &r);
// 0x252799: one tick of the gift list's count mode: B redraws the row, A sets
// the count kept at +0x51, LEFT/RIGHT (C = +-1) one copy more or less (0 to the
// copies owned, refused by 0x252A7D for a 7th kind); then 0x252A3B and record
// 0x24B2E1 ("6 - kinds chosen" at tile 0x1F0). The cursor's row blinks as in
// the deck list's count mode (0x251F44), with card_list.* tiles.
void gift_step(Bus &bus, Regs &r);
// 0x2529E7 with the count tiles at `tiles` + 5 * row (row = C): "chosen/owned"
// (0x510E / 0x64F6 + card, the whole bytes) as " n/ m". BC and DE kept.
void chosen_count_cell(Bus &bus, Regs &r, uint16_t tiles);

// 0x2522C9 with the count tiles at `tiles` + 5 * row (row = C): "in deck/owned"
// of the row's card (DE = index in the tab) as " n/ m" in the big digits. BC and
// DE (16 bits) kept; the rest as the text renderer leaves it.
void count_cell(Bus &bus, Regs &r, uint16_t tiles);
// 0x252672 with the tiles at `tiles` + 2 * row: copies owned (0x550E + card & 0x7F).
void album_count_cell(Bus &bus, Regs &r, uint16_t tiles);

// 0x2182B1: writes `value` (16 bits) as decimal into `buf`, right-aligned in
// `width` characters (at most 5; leading zeros as blanks), then a 0 byte.
// `big` picks the digit glyphs: 0x30-0x39 with blank 0x40 (true) or the small
// digits 0x10-0x19 with the transparent blank 0x20 (false). Returns buf + width.
uint32_t number_text(Bus &bus, uint32_t buf, uint16_t value, uint8_t width, bool big);

} // namespace cf2::game::screens
