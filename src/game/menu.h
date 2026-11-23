// SPDX-License-Identifier: MIT
// Menu records (code 0E, docs/formats.md "Menu records") as data, and how a
// language pack lays one out again: a per-menu override from the pack's
// "layout" object, or the automatic layout (docs/l10n.md, "Layout").
//
// The ROM reads every menu from its record: the renderer's 0E handler
// (0x2061E2, text_render.cpp menu()) draws each label at the item's x/y, and
// the dialogue box's cursor code (0x205CAE move, 0x205D1A draw, dialogue.cpp)
// reads the same record through RAM 0x4174 (first item) and 0x4178 (each
// item's offset): the cursor cell is (x - 1, 2y) and the four movement bytes
// name the item each direction leads to. A record laid out again is therefore
// a record with other numbers: the loader writes them into the translation in
// the overlay (l10n.cpp), and the renderer clips each label to the width the
// layout gave it, so both paths keep reading one record. ROM menus (no pack)
// are never touched.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace cf2::game::menu {

// Tiles per row of the dialogue window (RAM 0x415C) in every menu the game
// shows: the probe measured 18 for all 70 menu strings (ja.json "menu_items").
constexpr int kWindowCols = 18;
// Menu rows a record can address: y 0, 1, else 2 (0x2061E2: row start 0,
// width, 2 * width).
constexpr int kRows = 3;

struct Item {
	int x = 0, y = 0;
	int up = 0, down = 0, left = 0, right = 0;  // item indices
	int width = 0;  // tiles the label may take (set by the layout); 0 = not laid out
};

struct Menu {
	int count = 0, cursor = 0, c = 0;
	std::vector<Item> items;
};

// The window column an item's row starts at (in tiles from the menu's first
// text tile, row width `cols`), as 0x2061E2 computes it.
int row_start(int y, int cols);

// Items the cursor can reach from the menu's first cursor item by the
// movement links (a "prompt" item, the question text a menu shows as an item,
// is not reachable: docs/notes-l10n.md "Menu records: the prompt is an item").
std::vector<bool> reachable(const Menu &m);

// The room the record gives item i: from its x up to the next item's cursor
// cell (x - 1) on the same row, or the row's end.
int room(const Menu &m, int i, int cols = kWindowCols);

// Automatic layout (docs/l10n.md, "Layout"). `tiles[i]` = tiles label i takes
// (measured with the pack's fonts; inserts at their nominal width).
//   1. Items the cursor cannot reach keep x and y; every item's width is first
//      its room (up to the next item's cursor cell or the row end).
//   2. If every reachable label fits its room in the record (room()), x and y
//      stay and each width is that room.
//   3. Else the reachable items keep their grid: row = rank of y, column = rank
//      of x among the reachable items. Column j needs 1 + (widest label in it)
//      tiles (the cursor cell, then the label). If the columns fit in `cols`,
//      the spare tiles are shared out equally after each column (remainder to
//      the last); else every column gets its cursor cell and the label tiles
//      are cut, one tile at a time from the widest column (the leftmost of
//      equals), until they fit. Column j starts at the sum of the cells
//      before it; its items get x = start + 1. Each label's width is then
//      its room on its own row (room()): up to the next item's cursor cell or
//      the row's end, so an item alone on its row gets the rest of the row.
//   The grid and the order of the items are kept, so the record's movement
//   links stay valid and are kept.
// Returns false (and leaves m unchanged) when the menu has no reachable item.
bool auto_layout(Menu &m, const std::vector<int> &tiles, int cols = kWindowCols);

// Movement links from the positions (for an override with "links": "auto"):
// left/right = the reachable item before/after on the same row (wrapping),
// up/down = in the row above/below (wrapping over the rows that have reachable
// items) the item whose x is nearest (the left one of a tie). An item alone on
// its row/column links to itself. Unreachable items keep their links.
void derive_links(Menu &m);

// A pack's override of one menu (layout key "menu.<text id>"). Fields < 0
// keep the record's value.
struct ItemOverride {
	int x = -1, y = -1, width = -1, up = -1, down = -1, left = -1, right = -1;
};
struct Override {
	bool automatic = false;    // "auto": lay it out automatically (auto_layout)
	bool links_auto = false;   // "links": "auto": derive_links after the positions
	std::vector<ItemOverride> items;
};

// Applies `o` to `m` (widths not given become room()). Checks the result:
// links name items of the menu, every label stays on its row, the cells of a
// row (cursor cell + label) do not overlap. False with a message and `m`
// unchanged otherwise.
bool apply(Menu &m, const Override &o, const std::vector<int> &tiles, std::string *err, int cols = kWindowCols);

// Checks a laid-out menu (every item has a width): the label is on its row and
// the cells of one row do not overlap. False with a message naming the items.
bool check(const Menu &m, std::string *err, int cols = kWindowCols);

} // namespace cf2::game::menu
