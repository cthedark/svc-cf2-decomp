// SPDX-License-Identifier: MIT
// Layout fields of the card screens (beyond the card list and album fields in
// layout.h): the duel hand list and the card viewer. Registered with the
// layout table through layout::card_fields() (layout.h); a pack sets them in
// its "layout" object like any other field. With the ROM's values the readable
// code leaves every register and byte as the ROM routine does.
// Evidence: docs/notes-game.md (2026-11-22, wave 6, cards worker).
#pragma once

#include "layout.h"

namespace cf2::game::layout {

enum CardId : uint8_t {
	// Duel hand list (0x2195C9): 5 rows of card names on scroll plane 1.
	HAND_NAME_X = COUNT,  // column of the names
	HAND_TOP,             // map row of the first name
	HAND_NAME_TILES,      // tiles per name
	// Card viewer, page 1 (0x24DE7D): the ability.
	VIEW_KIND_X,          // ability kind icon column (1 tile)
	VIEW_ABILITY_X,       // ability name column (or the "no ability" label)
	VIEW_ABILITY_Y,       // their row
	VIEW_ABILITY_TILES,   // tiles for the ability name / label
	VIEW_TEXT_X,          // ability text area: first column
	VIEW_TEXT_Y,          //   first row
	VIEW_TEXT_COLS,       //   tiles per row
	VIEW_TEXT_ROWS,       //   rows
	// Card shop and trade machine list (page 0x252C64, wave 7): 5 rows from map row 3.
	SHOP_KIND_X,          // ability kind icon column (1 tile, plane 1)
	SHOP_NAME_X,          // card name column (plane 2)
	SHOP_NAME_TILES,      // card name tiles per row
	SHOP_COUNT_X,         // "chosen/owned" column (5 tiles, plane 2)
	SHOP_COPIES_X,        // copies owned column of the trade machine's lists (2 tiles, plane 2)
	// Deck building button bar (text 51, けってい / やめる / くずす): its cursor
	// (descriptor 0x249CFF, cursor.h), 3 items from (x, y), `step` tiles apart.
	DECK_BAR_CURSOR_X,
	DECK_BAR_CURSOR_Y,
	DECK_BAR_CURSOR_STEP,
	CARD_FIELDS_END
};

inline int get(CardId id) { return get(Id(id)); }

} // namespace cf2::game::layout
