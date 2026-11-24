// SPDX-License-Identifier: MIT
// The high-resolution renderer (docs/upscale.md, "Render model as built"): draws a
// recorded frame (record.h) at scale N (1-8) with the K2GE's layer order, priority,
// window, sprite chaining and flips, colour-0 transparency and K1GE mono mode.
// Tile art comes from art providers, then hi-res pack art (art.h), then a built-in
// filter (filter.h). With the nearest filter and no art the output is the native
// frame scaled by N, pixel for pixel (tools: cf2-hires-check; tests: hires_*).
#pragma once

#include "art.h"
#include "filter.h"
#include "record.h"

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace cf2::hires {

// What is being drawn, for an ArtProvider.
struct CellQuery {
	int plane;       // 0 = plane 1 (VRAM 0x9000), 1 = plane 2 (0x9800)
	int cell;        // 32 * row + column
	uint16_t entry;  // the map entry (flip bits, palette, slot)
	int slot;        // character slot 0-511
	const uint8_t *drawn;  // the 16 bytes the K2GE draws there
	uint64_t raw_key;      // tile_key of the slot's character RAM as written
	int line;              // first source line the cell is resolved on
};
struct SpriteQuery {
	int sprite;      // 0-63
	uint16_t attr;   // sprite attribute word (flips, priority, chain, slot)
	int palette;     // palette code (0x8C00 + n), or the mono palette bit
	int slot;
	const uint8_t *drawn;
	uint64_t raw_key;
	int line;
};

// Supplies art for tiles before pack art and filters (the hi-res text layer).
// Returned tiles are unflipped (the entry's flips are applied), (8 * scale)^2,
// owned by the provider and valid until the next render() call. Results are
// cached for the frame until character/map RAM changes (Renderer::invalidate()).
class ArtProvider {
public:
	virtual ~ArtProvider() = default;
	virtual const HiTile *cell_art(const CellQuery &, int /*scale*/) { return nullptr; }
	virtual const HiTile *sprite_art(const SpriteQuery &, int /*scale*/) { return nullptr; }
};

class Renderer {
public:
	Renderer();

	void set_scale(int n);  // 1-8
	int scale() const { return m_n; }
	int width() const { return ngpc::kScreenW * m_n; }
	int height() const { return ngpc::kScreenH * m_n; }
	void set_filter(Filter f);
	Filter filter() const { return m_filter; }
	// The cross-layer edge pass (docs/upscale.md "Polish: edges across layers"):
	// after the frame is composed, EPX corner rules on the composited native colours
	// round corners where the 3x3 neighbourhood mixes layers (a sprite over a plane,
	// a plane over the back colour), which the per-tile filter never smooths. Only
	// with a smoothing filter: with Filter::Nearest it does nothing (exactness).
	void set_edges(bool on) { m_edges = on; }
	bool edges() const { return m_edges; }
	void set_art(PackArt *art) { m_art = art; m_art_primed = false; invalidate(); }  // not owned
	void add_provider(ArtProvider *p) { m_providers.push_back(p); invalidate(); }
	void invalidate() { ++m_gen; ++m_spr_gen; }

	// Draws a complete record into out (width() x height() of 0x00RRGGBB;
	// stride in pixels).
	void render(const FrameRecord &rec, uint32_t *out, int stride);

	struct Stats {
		uint64_t frames = 0, provider = 0, pack = 0, filtered = 0, detail = 0, edge_corners = 0;
	};
	const Stats &stats() const { return m_stats; }

private:
	struct Res {
		const HiTile *tile = nullptr;
		bool flip = false;  // apply the entry's/sprite's flips (art); filter output is already on screen
		uint8_t source = 0; // 0 filter, 1 pack, 2 provider
	};
	struct Spr {
		uint8_t x, y;
		uint16_t data;
		int index;
	};

	int m_n = 1;
	Filter m_filter = Filter::Nearest;
	bool m_edges = false;
	// Edge pass: per native pixel, the layer that drew it (0 back/window, 1 back
	// plane, 2 front plane, 3-5 sprites of priority 1-3) and its colour.
	std::array<uint8_t, ngpc::kScreenW * ngpc::kScreenH> m_tag{};
	std::array<uint32_t, ngpc::kScreenW * ngpc::kScreenH> m_ncol{};
	PackArt *m_art = nullptr;
	bool m_art_primed = false;
	uint64_t m_art_version = 0;  // PackArt::version() after this renderer's last update
	std::vector<ArtProvider *> m_providers;

	VramView m_v;  // character/map state at the line being drawn
	std::array<uint8_t, 0x2000> m_art_raw{};
	std::array<uint8_t, 0x1000> m_art_map{};

	uint32_t m_gen = 1, m_spr_gen = 1;
	std::array<Res, 2048> m_cell_res{};
	std::array<uint32_t, 2048> m_cell_gen{};
	std::array<Res, 64> m_spr_res{};
	std::array<uint32_t, 64> m_spr_res_gen{};
	std::unordered_map<uint64_t, HiTile> m_filtered;

	// Per line: colours (0x00RRGGBB and 12-bit) per layer, palette code, index.
	uint32_t m_lut[3][16][4];  // 0 plane 1, 1 plane 2, 2 sprites
	uint16_t m_lut12[3][16][4];
	bool m_compat = false;
	std::array<uint8_t, 64> m_sx{}, m_sy{};  // chained sprite positions this line
	std::array<uint8_t, 64> m_sprcode{};    // sprite palette codes this line
	Spr m_list[64];
	int m_count = 0;
	int m_line = 0;
	Stats m_stats;

	void build_luts(const LineState &s);
	void build_sprites(int y, const LineState &s);
	const Res &cell(int pc);
	const Res &sprite(int i, const LineState &s);
	const HiTile *filtered(const uint8_t *grid);
	void draw_plane_row(int p, int y, int r, const LineState &s, uint32_t *row, uint8_t tag, uint8_t *tags,
	                    uint32_t *cols);
	void draw_sprite_row(int prio, int y, int r, uint32_t *row, uint8_t *tags, uint32_t *cols);
	void edge_pass(uint32_t *out, int stride);
	int palcode_entry(uint16_t entry) const { return m_compat ? (entry >> 13) & 1 : (entry >> 9) & 15; }
};

// Nearest upscale of a native frame (0x00RRGGBB, 160x152) by n into out (stride
// in pixels): the exactness reference.
void scale_nearest(const uint32_t *native, int n, uint32_t *out, int stride);

} // namespace cf2::hires
