// SPDX-License-Identifier: MIT
// The card screens' layout fields (layout_cards.h). ROM values: the duel hand
// list's command record 0x21961F and row table 0x21962D; the card viewer's
// records 0x24E67C (kind icon), 0x24E68A (ability name), 0x24E698 (AC/RE
// label) and 0x24E6B4 (ability text). Evidence: docs/notes-game.md (wave 6).
#include "layout_cards.h"

namespace cf2::game::layout {

namespace {

constexpr int kScreenCols = 20, kScreenRows = 19;
constexpr int kHandRows = 5;
// The ability name goes into tiles 0xA1.. and the AC/RE label into 0xA0..;
// tile 0xAC is the kind icon: 11 name tiles at most (the screen leaves
// 0xA9-0xAB unused: frames of deck_save's album viewer, wave 6).
constexpr int kMaxAbilityTiles = 11;
// The ability text area draws into the 54 tiles 0x60-0x95.
constexpr int kTextTiles = 54;
// The shop list's 5 name cells sit at 0x160 + n * row, below its count cells at
// 0x1A0: 5 x 12 = 60 of the 64 tiles between (screens.h, shop_page).
constexpr int kMaxShopNameTiles = 12;

} // namespace

const std::vector<Field> &card_fields()
{
	static const std::vector<Field> f = {
		{ Id(HAND_NAME_X), "hand.name.x", 3, 0, kScreenCols - 1, "duel hand list: column of the card names" },
		{ Id(HAND_TOP), "hand.top", 3, 0, kScreenRows - kHandRows, "duel hand list: map row of the first of 5 names" },
		{ Id(HAND_NAME_TILES), "hand.name.tiles", 8, 1, 8, "duel hand list: tiles per card name" },
		{ Id(VIEW_KIND_X), "card_view.kind.x", 1, 0, kScreenCols - 1, "card viewer: column of the ability kind icon" },
		{ Id(VIEW_ABILITY_X), "card_view.ability.x", 2, 0, kScreenCols - 1, "card viewer: column of the ability name (AC/RE label one left)" },
		{ Id(VIEW_ABILITY_Y), "card_view.ability.y", 13, 0, kScreenRows - 1, "card viewer: row of the ability name and kind icon" },
		{ Id(VIEW_ABILITY_TILES), "card_view.ability.tiles", 8, 1, kMaxAbilityTiles, "card viewer: tiles for the ability name (AC/RE label: 2 more)" },
		{ Id(VIEW_TEXT_X), "card_view.text.x", 1, 0, kScreenCols - 1, "card viewer: ability text area, first column" },
		{ Id(VIEW_TEXT_Y), "card_view.text.y", 15, 0, kScreenRows - 1, "card viewer: ability text area, first row" },
		{ Id(VIEW_TEXT_COLS), "card_view.text.cols", 18, 1, kScreenCols, "card viewer: ability text area, tiles per row" },
		{ Id(VIEW_TEXT_ROWS), "card_view.text.rows", 3, 1, kScreenRows, "card viewer: ability text area, rows (cols x rows at most 54)" },
		// (wave 7) the card shop / trade machine list 0x252C64: records 0x252D2E-0x252D65
		{ Id(SHOP_KIND_X), "card_shop.kind.x", 2, 0, kScreenCols - 1, "card shop / trade machine list: column of the ability kind icon" },
		{ Id(SHOP_NAME_X), "card_shop.name.x", 3, 0, kScreenCols - 1, "card shop / trade machine list: column of the card name" },
		{ Id(SHOP_NAME_TILES), "card_shop.name.tiles", 8, 1, kMaxShopNameTiles, "card shop / trade machine list: tiles for the card name" },
		{ Id(SHOP_COUNT_X), "card_shop.count.x", 13, 0, kScreenCols - 5, "card shop / trade machine list: column of \"chosen/owned\" (5 tiles)" },
		{ Id(SHOP_COPIES_X), "card_shop.copies.x", 16, 0, kScreenCols - 2, "trade machine lists: column of the copies owned (2 tiles)" },
		// (wave 7) the deck building button bar's cursor: descriptor 0x249CFF (cursor.h)
		{ Id(DECK_BAR_CURSOR_X), "deck_bar.cursor.x", 2, 0, kScreenCols - 1, "deck building button bar (text 51): cursor column of the first item" },
		{ Id(DECK_BAR_CURSOR_Y), "deck_bar.cursor.y", 1, 0, kScreenRows - 1, "deck building button bar: cursor row" },
		{ Id(DECK_BAR_CURSOR_STEP), "deck_bar.cursor.step", 6, 1, 9, "deck building button bar: columns from one item's cursor to the next (3 items)" },
		// (wave 8) the lists with fixed columns: descriptors 0x247FA8, 0x24903B, 0x24904B
		{ Id(GLOSSARY_COL0), "glossary.col0", 0, 0, 10, "glossary pages (text 351/352, rows of 13): first column of the left entries (cursor one left)" },
		{ Id(GLOSSARY_COL1), "glossary.col1", 7, 2, 12, "glossary pages: first column of the right entries (cursor one left)" },
		{ Id(CARD_MENU_COL0), "card_menu.col0", 1, 1, 15, "CARD MENU (text 41, rows of 18): first column of the left entries (cursor one left)" },
		{ Id(CARD_MENU_COL1), "card_menu.col1", 11, 3, 17, "CARD MENU: first column of the right entries (cursor one left)" },
		{ Id(BUILD_CHOICE_COL0), "build_choice.col0", 2, 1, 15, "deck build choice (text 44, rows of 18): first column of the left entries (cursor one left)" },
		{ Id(BUILD_CHOICE_COL1), "build_choice.col1", 12, 3, 17, "deck build choice: first column of the right entries (cursor one left)" },
		{ Id(HAND_NAME_ROWS), "hand.name.rows", 1, 1, 2, "duel hand list: rows per card name (2 = word-wrapped onto the free row under it)" },
		{ Id(LIST_CURSOR_X), "card_list.cursor.x", 1, 0, kScreenCols - 1, "every card list (deck building, album, gift, shop, trade machine): column of the cursor arrow (a sprite)" },
	};
	return f;
}

bool check_card_fields(const Table &t, std::string *err)
{
	auto fail = [&](const std::string &m) {
		if (err)
			*err = "layout: " + m;
		return false;
	};
	auto v = [&](CardId id) { return t.get(Id(id)); };
	if (v(HAND_NAME_X) + v(HAND_NAME_TILES) > kScreenCols)
		return fail("hand.name.x + hand.name.tiles runs off the screen (20 columns)");
	if (v(HAND_NAME_ROWS) == 2 && v(HAND_TOP) + 2 * (kHandRows - 1) + 1 > kScreenRows - 1)
		return fail("hand.top with hand.name.rows 2: the last name's second row runs off the screen (19 rows)");
	if (v(VIEW_ABILITY_X) + v(VIEW_ABILITY_TILES) > kScreenCols)
		return fail("card_view.ability.x + card_view.ability.tiles runs off the screen (20 columns)");
	if (v(VIEW_ABILITY_X) < 1)
		return fail("card_view.ability.x must be at least 1 (the AC/RE label starts one column left)");
	if (v(VIEW_TEXT_COLS) * v(VIEW_TEXT_ROWS) > kTextTiles)
		return fail("card_view.text.cols x card_view.text.rows is more than the 54 tiles the area has");
	if (v(VIEW_TEXT_X) + v(VIEW_TEXT_COLS) > kScreenCols)
		return fail("card_view.text.x + card_view.text.cols runs off the screen (20 columns)");
	if (v(VIEW_TEXT_Y) + v(VIEW_TEXT_ROWS) > kScreenRows)
		return fail("card_view.text.y + card_view.text.rows runs off the screen (19 rows)");
	if (v(DECK_BAR_CURSOR_X) + 2 * v(DECK_BAR_CURSOR_STEP) > kScreenCols - 1)
		return fail("deck_bar.cursor.x + 2 x deck_bar.cursor.step runs off the screen (the third item's cursor)");
	return true;
}

} // namespace cf2::game::layout
