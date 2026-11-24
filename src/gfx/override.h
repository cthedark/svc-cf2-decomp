// SPDX-License-Identifier: MIT
// Native-size tile substitution for override packs (pack.h), done in the K2GE
// renderer's view of character RAM, never in the RAM the CPU sees.
//
// How it works (docs/text-graphics.md, "Override packs"):
//   - Before each visible line, the 512 character tiles in VRAM are compared
//     with the copy seen last; a changed tile is hashed (tile_key) and looked
//     up among the pack's keys.
//   - An item is active while at least min_tiles of its distinct keys are in
//     character RAM. That keeps a single common tile (a blank, a frame piece)
//     from being replaced on a screen that only happens to share it.
//   - The renderer then draws from a shadow of character RAM where each tile
//     whose key belongs to an active item holds the replacement. A "solo"
//     tile is replaced whenever it is in character RAM, active item or not.
//   - A position-keyed tile (PackTile::cells) is never put in the shadow: the
//     hook points the scroll plane cells it names at the replacement while the
//     cell's entry shows that tile and the item is active or the tile is solo
//     (K2GE RenderHook::cell_chars).
// The game's RAM, VRAM and timing are untouched, so a run with a pack plays
// exactly as one without; only the picture differs.
#pragma once

#include "pack.h"

#include "ngpc/k2ge.h"

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace cf2::gfx {

class TileOverrides final : public ngpc::RenderHook {
public:
	explicit TileOverrides(const Pack &pack);

	void install(ngpc::K2GE &k2ge);    // sets k2ge.render_hook
	void uninstall(ngpc::K2GE &k2ge);

	void before_line(int line, const ngpc::K2GE &k2ge) override;

	// Diagnostics: items active now, and every item that was ever active.
	std::vector<std::string> active_items() const;
	const std::vector<bool> &ever_active() const { return m_ever; }
	const Pack &pack() const { return m_pack; }
	// For a later high-resolution renderer: the item and pack tile index whose
	// replacement is in character slot `slot` (0-511) now, or {-1, -1}.
	std::pair<int, int> slot_source(int slot) const;

private:
	struct KeyRef {
		std::vector<std::pair<int, int>> uses;  // (item, tile index in the item)
		int count = 0;                          // character slots holding this key
	};
	Pack m_pack;
	std::unordered_map<uint64_t, int> m_key_index;  // key -> m_keys index
	std::vector<KeyRef> m_keys;
	std::vector<int> m_present;  // per item: distinct keys in character RAM
	std::vector<bool> m_active, m_ever;
	std::array<uint8_t, 0x2000> m_seen{};    // character RAM as last compared
	std::array<uint8_t, 0x2000> m_shadow{};  // what the renderer draws
	std::array<int, 512> m_slot_key{};       // m_keys index per slot, -1 none
	std::array<std::pair<int, int>, 512> m_slot_src{};
	bool m_primed = false;
	int m_replaced = 0;  // slots whose shadow differs from VRAM

	// Position-keyed tiles: (key index << 11 | plane << 10 | cell) -> every (item,
	// tile) naming that tile in that cell (the highlighted buttons of one menu row
	// share their plain tiles); the first active or solo one is drawn.
	std::unordered_map<uint64_t, std::vector<std::pair<int, int>>> m_cell_tiles;
	std::array<uint8_t, 0x1000> m_seen_map{};  // map VRAM 0x1000-0x1FFF as last compared
	std::array<const uint8_t *, 2048> m_cells{};  // per plane cell: replacement or nullptr
	int m_cell_count[2] = { 0, 0 };

	void set_slot(int slot, const uint8_t *tile);
	void refresh_slot(int slot);
	void refresh_cells(const ngpc::K2GE &k2ge);
};

} // namespace cf2::gfx
