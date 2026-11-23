// SPDX-License-Identifier: MIT
// The card list's display order and paging (deck building list and album).
//
// The list shows a tab's cards (SNK 1-160, Capcom 161-320, AC 321-384, RE
// 385-424; first card at screen record +0x44, tab at +0x46) in a display order
// held at RAM 0x66EC (u8 per position: the card's index within the tab). OPTION
// cycles the sort mode (+0x4B, 0-4); every mode puts the cards the player has
// seen (0x550E + card, bit 7) first and the unseen ones after them in number
// order:
//   0  number: every card in number order (seen or not)
//   1  BP: seen cards by BP 15 down to 1 (record +0x28), each BP in number
//      order (a seen card with BP 0 or above 15 is left out); the AC and RE
//      tabs, which have no BP, list the seen cards in number order
//   2  SP: by SP (record +0x29) from 6 (SNK, Capcom), 15 (AC) or 10 (RE) down to 0
//   3  ability kind (record +0x23) 3 down to 0
//   4  rarity (record +0x20) 4 (S) down to 0 (D)
// No mode looks at a card's name, so a language pack never changes the order
// (docs/notes-game.md, wave 6: "Sort order").
// Paging: 8 rows per page; the deck list counts only owned cards (0x64F6 +
// card != 0), the album every card of the tab. Evidence: the disassembly of
// 0x25347A-0x2537EC, 0x252233-0x2522AC, 0x252626-0x25264F.
#pragma once

#include "bus.h"
#include "regs.h"

#include <cstdint>

namespace cf2::game::card_sort {

constexpr uint32_t kOrder = 0x66EC;        // u8 per position: index within the tab
constexpr uint32_t kTabSizes = 0x253462;   // u16 per tab
constexpr uint32_t kSortModes = 0x2537ED;  // u32 per mode: the ROM's sort routines

// 0x25347A: the sort for the screen record XIZ (mode +0x4B, kept to 0-4), then
// the sort label and mode icon under the list (ROM code from 0x2534AF, called
// as it is). Every register as the ROM routine leaves it.
void sort(Bus &bus, Regs &r);
// The sort modes (the ROM's 0x25353A, 0x25359E, 0x253619, 0x253698, 0x25377E)
// and the seen-then-unseen order 0x253558 the BP mode uses for AC/RE.
void by_number(Bus &bus, Regs &r);
void seen_then_unseen(Bus &bus, Regs &r);
void by_bp(Bus &bus, Regs &r);
void by_sp(Bus &bus, Regs &r);
void by_kind(Bus &bus, Regs &r);
void by_rarity(Bus &bus, Regs &r);

// 0x252233: the deck list's page count: +0x48 = pages of the owned cards of
// the tab, 8 per page, minus 1 (0 when none), then 0x252273: +0x47 (page)
// kept in range (0xFF = last page, past the last = first).
void list_pages(Bus &bus, Regs &r);
// 0x252626: the same for the album (every card of the tab counts).
void album_pages(Bus &bus, Regs &r);
// 0x253445: +0x44 = the first card number of the tab +0x46 (1, 161, 321, 385).
void tab_first(Bus &bus, Regs &r);
// 0x2533FD: the page number (+0x47 + 1, small digits) in tiles 0x1E8-0x1E9,
// put on the map at (18, 2).
void page_number(Bus &bus, Regs &r);

} // namespace cf2::game::card_sort
