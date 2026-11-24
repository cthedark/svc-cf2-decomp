// SPDX-License-Identifier: MIT
// Draw records for the hi-res text layer (docs/upscale.md, "Hi-res text").
//
// The text engine's pack path (src/game/text_render.cpp) packs the glyphs of
// a translated string into the 8x8 tiles of a text area. While records are on,
// it also reports each *run* it packs: the tiles it wrote (in order, with the
// 16 bytes written), the glyphs (code point, pen x in native pixels from the
// left edge of the run's first tile, native advance) and the colours. The
// hi-res renderer later asks find() which run a tile it is about to draw
// belongs to, and redraws that tile's part of the run from a larger font.
//
// Records only observe: they never touch the bus, VRAM or timing, and are off
// unless a frontend turns them on. find() checks the tile's current bytes
// against the bytes the text engine wrote, so a tile the game has since
// cleared or reused for anything else is not text any more, with no
// invalidation protocol.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace cf2::hires::text {

struct GlyphRec {
	char32_t cp = 0;
	int16_t x = 0;         // pen x in native pixels from the left of the run's first tile
	uint8_t advance = 0;   // native advance in pixels
	int8_t left = 0;       // native bitmap's left edge relative to the pen
	uint8_t width = 0;     // native bitmap width in pixels
};

using TileBytes = std::array<uint8_t, 16>;

struct Run {
	uint64_t serial = 0;            // order of recording (1, 2, ...)
	uint8_t paper = 1, ink = 3;     // colour indices 0-3 the tiles were drawn in
	std::vector<uint16_t> tiles;    // tile numbers (0-511), cell k = tiles[k]
	std::vector<GlyphRec> glyphs;   // in pen order
};

struct Hit {
	const Run *run = nullptr;
	int cell = 0;  // index into run->tiles
};

class Records {
public:
	bool on = false;

	// --- the text engine's side (src/game/text_render.cpp) -------------------
	// Starts a new run (ending the one in progress, if any); returns its handle.
	std::shared_ptr<Run> begin_run(uint8_t paper, uint8_t ink);
	// The next tile of `run`: its number and the 16 bytes written to it.
	void cell(const std::shared_ptr<Run> &run, uint16_t tile, const TileBytes &bytes);
	// A tile the text engine wrote outside any run (a ROM glyph): not pack text.
	void forget(uint16_t tile);

	// --- the renderer's side ----------------------------------------------------
	// The run that last wrote `tile` (or the one before it), if `bytes` (its 16
	// bytes now) are what that run wrote. False otherwise.
	bool find(uint16_t tile, const uint8_t *bytes, Hit &out) const;
	// The runs recorded since the last start_frame() (tools, debugging).
	void start_frame() { m_frame.clear(); }
	const std::vector<std::shared_ptr<Run>> &frame_runs() const { return m_frame; }

	// Diagnostics: the run that last wrote `tile` and the bytes it wrote, whatever
	// the tile holds now (nullptr = none).
	const Run *last(uint16_t tile, TileBytes *bytes = nullptr) const
	{
		const Entry &e = m_tiles[tile & 0x1FF];
		if (bytes)
			*bytes = e.bytes;
		return e.run.get();
	}

	void clear();
	uint64_t runs_recorded() const { return m_serial; }

private:
	struct Entry {
		std::shared_ptr<Run> run;
		int cell = 0;
		TileBytes bytes{};
	};
	// Per tile: the last write and the one before it. A tile rewritten during a
	// frame shows its old bytes on the lines drawn before the write, so those
	// still find their (previous) run instead of losing hi-res text for a frame.
	std::array<Entry, 512> m_tiles, m_prev;
	std::vector<std::shared_ptr<Run>> m_frame;
	uint64_t m_serial = 0;
};

Records &records();

// The bytes draw_tile() writes for a pack-font tile (paper 1, ink 3) in
// `paper`/`ink` (the same recolouring as src/game/text.cpp).
TileBytes recoloured(const TileBytes &font_tile, uint8_t paper, uint8_t ink);

} // namespace cf2::hires::text
