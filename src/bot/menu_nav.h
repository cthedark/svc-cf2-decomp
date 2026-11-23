// SPDX-License-Identifier: MIT
// Moving a cursor to a wanted item, from the game's own navigation data.
#pragma once

#include "memory.h"

#include <cstdint>
#include <vector>

namespace cf2bot {

// Menu record items (docs/formats.md, Menu records): x, y, up, down, left, right,
// label ... 0B. RAM 0x4174 points at the first item.
struct MenuItem {
	int x = 0, y = 0;
	int nav[4] = { -1, -1, -1, -1 };  // up, down, left, right: item index or -1
};
std::vector<MenuItem> read_menu_items(const Memory &mem, uint32_t items, int max_items = 16);
// The same for exactly `count` items (RAM 0x4168), including a prompt item placed
// at x = 0 in the middle of the record (texts 5031, 5090), where read_menu_items stops.
std::vector<MenuItem> read_menu_record(const Memory &mem, uint32_t items, int count);

// The pad bit that moves the cursor from `from` one step closer to `to` along the
// items' navigation links (breadth-first), or 0 if `to` cannot be reached.
uint8_t menu_step(const std::vector<MenuItem> &items, int from, int to);

// A row of n positions that wraps (field slots): the shorter way round.
uint8_t ring_step(int from, int to, int n, uint8_t fwd, uint8_t back);

} // namespace cf2bot
