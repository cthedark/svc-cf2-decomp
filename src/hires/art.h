// SPDX-License-Identifier: MIT
// Hi-res tiles and the art of cf2-gfx/2 packs (docs/upscale.md, "Pack format").
#pragma once

#include "gfx/pack.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace cf2::hires {

// One 8x8 tile at scale N: (8N)^2 colour indices 0-3 (0 = transparent), stored
// unflipped, plus optional RGB detail (0x00RRGGBB) drawn only while the tile's live
// colours 1-3 equal detail_pal.
struct HiTile {
	int size = 0;  // 8N
	std::vector<uint8_t> idx;
	std::vector<uint32_t> detail;  // empty = none
	std::array<uint16_t, 3> detail_pal{};
	bool has_detail() const { return !detail.empty(); }
};

// Nearest resampling of a tile to another size (S -> N).
HiTile resample(const HiTile &t, int size);

// Binary netpbm: P5 (grey) or P6 (RGB), maxval <= 255. Returns false with *err.
struct Image {
	int w = 0, h = 0, channels = 0;  // 1 or 3
	std::vector<uint8_t> px;
};
bool load_netpbm(const std::string &path, Image &out, std::string *err);
bool parse_netpbm(const std::vector<uint8_t> &bytes, Image &out, std::string *err);
// PNG (src/hires/png.cpp, stb_image): greyscale (1, 2, 4, 8 or 16 bits; with or
// without alpha) -> 1 channel holding the stored values (a 2-bit PNG's 0-3 stay 0-3),
// RGB / RGBA -> 3 channels (alpha dropped). Palette PNGs are refused: stb_image
// expands them to RGB, losing the indices.
bool is_png(const std::vector<uint8_t> &bytes);
bool parse_png(const std::vector<uint8_t> &bytes, Image &out, std::string *err);
// Either format, chosen by the file's first bytes (not its name).
bool load_image(const std::string &path, Image &out, std::string *err);

// The hi-res art of a pack, cut into tiles, and which of it is drawn for the
// current character/map RAM (the same item rules as src/gfx/override.*: an item is
// active while min_tiles of its keys are in character RAM; solo tiles always;
// position-keyed tiles only in their cells).
class PackArt {
public:
	// Loads every item's images. Items without "hires" are skipped. False on a
	// bad image (size, values); *err names the item.
	bool load(const cf2::gfx::Pack &pack, std::string *err);
	size_t tile_count() const { return m_tiles.size(); }
	bool empty() const { return m_tiles.empty(); }

	// Recomputes the selection from raw character RAM and map RAM. The selection
	// is shared by every renderer using this PackArt: version() changes on each
	// update, so a renderer can tell another one moved it.
	void update(const uint8_t *raw_chars, const uint8_t *map);
	uint64_t version() const { return m_version; }
	// The art drawn for slot `slot` (not position-keyed), or for plane cell
	// pc (plane * 1024 + cell, the cell's own art when position-keyed art
	// applies, else its slot's), at scale n; null = none.
	const HiTile *slot_art(int slot, int n);
	const HiTile *cell_art(int pc, int slot, int n);
	// Items whose art was drawn-eligible at the last update (diagnostics).
	std::vector<std::string> active_items() const;

private:
	struct ArtTile {
		int item;
		bool solo;
		std::vector<uint16_t> cells;
		HiTile native;                       // at the item's scale S
		std::array<std::unique_ptr<HiTile>, 9> at;  // resampled per N (1-8)
	};
	struct ItemInfo {
		std::string id;
		int min_tiles;
		std::vector<uint64_t> keys;  // distinct keys (tiles, art tiles, require)
	};
	std::vector<ArtTile> m_tiles;
	std::vector<ItemInfo> m_items;
	std::unordered_map<uint64_t, std::vector<int>> m_by_key;   // key -> art tiles (no cells)
	std::unordered_map<uint64_t, std::vector<std::pair<uint16_t, int>>> m_by_cell;  // key -> (pc, art tile)
	std::unordered_map<uint64_t, std::vector<int>> m_key_items;  // key -> items naming it
	std::vector<uint8_t> m_active;
	std::array<int, 512> m_slot{};       // art tile per slot, -1 none
	std::array<uint64_t, 512> m_slot_key{};
	std::array<int, 2048> m_cell{};      // art tile per plane cell, -1 none
	bool m_has_cells = false;
	uint64_t m_version = 0;

	const HiTile *get(int t, int n);
};

} // namespace cf2::hires
