// SPDX-License-Identifier: MIT
// Town map (background 16) navigation. The player stands on nodes of an 8-pixel
// grid (RAM 0x40C2 x, 0x40C6 y, words) and a tapped direction walks one road
// segment to the next node, if a road leaves that way. Places are rectangles
// (ROM table at (0x287104), read by 0x20BD73) that open with story flags
// (bit array at RAM 0x5A64, flag 0xC8 + place). The roads are not read from the
// ROM: the walker learns them by trying directions, then walks the known graph.
#pragma once

#include "memory.h"

#include <array>
#include <cstdint>
#include <map>
#include <vector>

namespace cf2bot {

namespace ram {
constexpr uint32_t kMapId = 0x4220;      // 0x10 = the town
constexpr uint32_t kPlayerX = 0x40C2, kPlayerY = 0x40C6;
constexpr uint32_t kPlaceHere = 0x4287;  // place the player stands on, 0xFF = none
constexpr uint32_t kStoryFlags = 0x5A64; // bit array: flag n = byte n >> 3, bit n & 7
constexpr uint32_t kPlaceTable = 0x287104;
constexpr uint32_t kTownMapPc = 0x20927C;  // continuation of the town-map task
} // namespace ram

struct Place {
	int id = 0;
	int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // inclusive (0x20BD73 compares that way)
	bool open = false;
	bool contains(int x, int y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
};

// Places of the current map with their open flags.
std::vector<Place> read_places(const Memory &mem);
bool story_flag(const Memory &mem, int flag);

class TownWalker {
public:
	// Pad bits: up, down, left, right.
	static constexpr uint8_t kDirPad[4] = { 0x01, 0x02, 0x04, 0x08 };

	// The player stands still at (x, y). Records where the previous move led,
	// then returns the direction (0-3) to try next towards any node inside
	// `target`, or -1 when already inside it or nothing is left to try.
	int next(int x, int y, const Place &target);
	// Number of nodes and known edges (for logs).
	size_t nodes() const { return m_edges.size(); }
	void forget_move() { m_pending = -1; }

private:
	using Node = std::pair<int, int>;
	static constexpr int kUnknown = -2, kBlocked = -1;
	// Per node and direction: index into m_nodes of the node reached, kBlocked or kUnknown.
	std::map<Node, std::array<int, 4>> m_edges;
	std::vector<Node> m_nodes;
	std::map<Node, int> m_index;
	int m_pending = -1;      // direction tried from m_from
	Node m_from{ -1, -1 };

	int index_of(const Node &n);
	std::array<int, 4> &edges_of(const Node &n);
};

} // namespace cf2bot
