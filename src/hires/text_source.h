// SPDX-License-Identifier: MIT
// Plugs the hi-res text layer (text_layer.h, hires::text::TileSource) into the
// renderer as an ArtProvider (render.h): each map cell or sprite asks the source
// for its tile (slot, the 16 bytes drawn); a hit is drawn like indexed art (flips,
// live palette, colour 0 transparent). docs/upscale.md "Render model as built".
//
//   cf2::hires::TextSourceProvider text(&layer);
//   renderer.add_provider(&text);
#pragma once

#include "render.h"
#include "text_layer.h"

#include <array>

namespace cf2::hires {

class TextSourceProvider final : public ArtProvider {
public:
	explicit TextSourceProvider(const text::TileSource *src) : m_src(src) {}

	const HiTile *cell_art(const CellQuery &q, int scale) override
	{
		return fill(m_cells[size_t(q.plane * 1024 + q.cell)], uint16_t(q.slot), q.drawn, scale);
	}
	const HiTile *sprite_art(const SpriteQuery &q, int scale) override
	{
		return fill(m_sprites[size_t(q.sprite)], uint16_t(q.slot), q.drawn, scale);
	}

private:
	const text::TileSource *m_src;
	// One buffer per cell and sprite: the renderer keeps the pointers for the frame.
	std::array<HiTile, 2048> m_cells;
	std::array<HiTile, 64> m_sprites;

	const HiTile *fill(HiTile &t, uint16_t slot, const uint8_t *bytes, int scale)
	{
		if (!m_src)
			return nullptr;
		t.size = 8 * scale;
		t.idx.resize(size_t(t.size) * size_t(t.size));
		t.detail.clear();
		return m_src->tile(slot, bytes, scale, t.idx.data()) ? &t : nullptr;
	}
};

} // namespace cf2::hires
