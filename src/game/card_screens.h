// SPDX-License-Identifier: MIT
// Card screens other than the deck list and album pages (screens.h): the duel
// hand list and the card viewer's ability page. Positions and tile counts come
// from the layout table (layout_cards.h); with the ROM's layout each routine
// leaves every register and byte as the ROM routine does.
// Evidence: docs/notes-game.md (2026-11-22, wave 6, cards worker).
#pragma once

#include "bus.h"
#include "regs.h"

#include <cstdint>

namespace cf2::game::card_screens {

// 0x2195C9: the duel hand list. XIX = the list record: the first index shown
// is +0 - +2 (likely the cursor's index and its row), +1 cards in the list, +4
// pointer to the cards (u16 each, card number in bits 0-8). Draws up to 5
// card names (from the first shown) into 8 tiles each at 0x60 + 8 * row and
// puts them on scroll plane 1 at (3, 3). XDE and XIX are kept (32-bit).
void hand_list(Bus &bus, Regs &r);

// 0x24DE7D: page 1 of the card viewer (XIZ = the viewer's record, +0x42 the
// card): the ability kind icon (tile 0xAC) and ability name (8 tiles from
// 0xA1) or "能力なし" (text 0x48) for a character card, the ACTION/REACTION
// label (text 0x46/0x47, 10 tiles from 0xA0) for an AC/RE card, and the
// ability text (text id at record +0x24) in an 18 x 3 tile area from 0x60.
void view_ability(Bus &bus, Regs &r);
// 0x24DFEB: page 2: the heading "キャラクターテキスト" (text 0x49; 0x4A for an
// AC/RE card) in the label's place and the profile text (text id at +0x26 of
// the card record XIZ+0x70 points to) in the text area.
void view_profile(Bus &bus, Regs &r);

} // namespace cf2::game::card_screens
