// SPDX-License-Identifier: MIT
// The hi-res text layer as an art provider of the hi-res renderer
// (src/hires/render.h ArtProvider; docs/upscale.md "Hi-res text"): a map cell or
// sprite tile whose bytes (as drawn) are a recorded pack-text tile gets the
// layer's hi-res tile, before pack art and the filter.
//
// Tiles are kept until trim() drops them; the renderer caches the pointers it
// got, so call Renderer::invalidate() whenever trim() returns true.
#pragma once

#include "hires/render.h"
#include "text_layer.h"

#include <cstdint>
#include <map>
#include <string>

namespace cf2::hires::text {

class TextArt final : public cf2::hires::ArtProvider {
public:
	explicit TextArt(const TileSource &src) : m_src(src) {}
	const cf2::hires::HiTile *cell_art(const cf2::hires::CellQuery &q, int scale) override { return get(q.slot, q.drawn, scale); }
	const cf2::hires::HiTile *sprite_art(const cf2::hires::SpriteQuery &q, int scale) override { return get(q.slot, q.drawn, scale); }
	// Drops every kept tile once more than `limit` are kept; true when it did.
	bool trim(size_t limit = 8192);
	uint64_t served() const { return m_served; }

private:
	const TileSource &m_src;
	std::map<std::string, cf2::hires::HiTile> m_tiles;  // key: slot, bytes, scale, run
	std::map<std::string, bool> m_none;                  // keys with no text tile
	uint64_t m_served = 0;
	const cf2::hires::HiTile *get(int slot, const uint8_t *bytes, int scale);
};

} // namespace cf2::hires::text
