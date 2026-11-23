// SPDX-License-Identifier: MIT
// Asset override packs: replacement graphics for tiles the game loads from the
// cartridge, keyed by a hash of the original tile, at native size and
// optionally (not drawn yet) at a higher resolution. File format and design:
// docs/text-graphics.md ("Override packs"); evidence: docs/notes-gfx.md.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace cf2::gfx {

using Tile = std::array<uint8_t, 16>;  // one K2GE 2bpp character, as in character RAM

// FNV-1a 64 of the 16 bytes of a tile: the key a pack names an original tile by.
uint64_t tile_key(const uint8_t *tile16);

struct PackTile {
	uint64_t key = 0;  // hash of the original tile
	Tile data{};       // the replacement, same 2bpp format
};

struct PackItem {
	std::string id;             // e.g. "title.press_a"; matches docs/text-graphics.md
	std::vector<PackTile> tiles;
	// Keys of the item's other original tiles (not replaced): they count for
	// min_tiles, so an item can be recognised by tiles it leaves alone.
	std::vector<uint64_t> require;
	// Shown while this many of the distinct keys (tiles + require) are in
	// character RAM; default all of them.
	int min_tiles = 0;
	// Higher-resolution art for the same item (Phase 7). Loaded as a path only;
	// the native renderer does not draw it (see the RenderHook notes).
	int hires_scale = 0;
	std::string hires_image;
};

class Pack {
public:
	// Reads a pack: a directory holding pack.json, or the .json file itself.
	bool load(const std::string &path, std::string *err);
	// The same from the text of a pack.json; `dir` resolves relative file names.
	bool parse(const std::string &text, const std::string &dir, std::string *err);

	const std::string &name() const { return m_name; }
	const std::vector<PackItem> &items() const { return m_items; }
	// Appends another pack's items (a language pack can reference several).
	void merge(const Pack &other);

private:
	std::string m_name;
	std::vector<PackItem> m_items;
};

// A language file (docs/l10n.md) names its override packs in "graphics": one
// path or an array of paths, relative to the language file. Loads and merges
// them into `out`; `*found` = whether the file names any. False on a read or
// parse error.
bool load_language_graphics(const std::string &lang_path, Pack &out, bool *found, std::string *err);

} // namespace cf2::gfx
