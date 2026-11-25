// SPDX-License-Identifier: MIT
// Asset override packs: replacement graphics for tiles the game loads from the
// cartridge, keyed by a hash of the original tile, at native size and
// optionally at a higher resolution (cf2-gfx/2, drawn by src/hires/). File
// format and design: docs/text-graphics.md ("Override packs"), docs/upscale.md
// ("Pack format"); evidence: docs/notes-gfx.md.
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
	// Replaced wherever it is in character RAM, even while its item is not
	// active (a tile only this lettering uses: no loading lag). JSON "solo".
	bool solo = false;
	// Position-keyed: when not empty, the tile is replaced only in these scroll
	// plane map cells (plane << 10 | cell, plane 0 = plane 1 at VRAM 0x9000,
	// 1 = plane 2 at 0x9800, cell = 32 * row + column), never in its character
	// slot, so the same original tile elsewhere keeps its picture. JSON
	// "cells": [[plane 1|2, cell], ...]. Like any tile it is drawn replaced while
	// its item is active, or always when it is also "solo".
	std::vector<uint16_t> cells;
	// cf2-gfx/2 (docs/upscale.md "Pack format"): where this tile's hi-res art is in
	// the item's image, in tiles (JSON "at": [column, row]; default the tile's
	// position in the item's list, row 0), and the colours 1-3 (12-bit) its detail
	// art was made for (JSON "palette"; else the item's).
	int at_col = 0, at_row = 0;
	bool has_palette = false;
	std::array<uint16_t, 3> palette{};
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
	// Higher-resolution art for the same item (Phase 7, docs/upscale.md). The native
	// renderer does not draw it; src/hires/ does.
	int hires_scale = 0;
	std::string hires_image;   // indexed art (PGM), path resolved against the pack
	std::string hires_detail;  // cf2-gfx/2: optional RGB detail art (PPM), or empty
	bool hires_has_palette = false;
	std::array<uint16_t, 3> hires_palette{};  // colours 1-3 the detail art was made for
	// cf2-gfx/2: tiles listed without "data": hi-res art only, never replaced at
	// native size (their keys are also in `require`, so they count for min_tiles).
	std::vector<PackTile> art_tiles;
};

class Pack {
public:
	// Reads a pack: a directory holding pack.json, or the .json file itself.
	bool load(const std::string &path, std::string *err);
	// The same from the text of a pack.json; `dir` resolves relative file names.
	bool parse(const std::string &text, const std::string &dir, std::string *err);

	const std::string &name() const { return m_name; }
	int format_version() const { return m_version; }  // 1 or 2 (after a merge: the highest)
	const std::vector<PackItem> &items() const { return m_items; }
	// Appends another pack's items (a language pack can reference several).
	void merge(const Pack &other);

private:
	std::string m_name;
	int m_version = 1;
	std::vector<PackItem> m_items;
};

// A language file (docs/l10n.md) names its override packs in "graphics": one
// path or an array of paths, relative to the language file. Loads and merges
// them into `out`; `*found` = whether any named pack was loaded. A named pack
// whose path does not exist is skipped and listed in `*missing` (when given):
// picture packs are built locally from the user's ROM, so a language file can
// be shared without them. False on a read or parse error.
bool load_language_graphics(const std::string &lang_path, Pack &out, bool *found, std::string *err,
                            std::vector<std::string> *missing = nullptr);
// The same for the language file's "hires" key: packs used only by the hi-res
// renderer (src/hires/, docs/upscale.md "Frontend"), never at native size.
bool load_language_hires(const std::string &lang_path, Pack &out, bool *found, std::string *err,
                         std::vector<std::string> *missing = nullptr);

} // namespace cf2::gfx
