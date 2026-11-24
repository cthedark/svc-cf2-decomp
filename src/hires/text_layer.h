// SPDX-License-Identifier: MIT
// The hi-res text layer (docs/upscale.md, "Hi-res text"): turns a tile the
// text engine filled with pack text into an indexed hi-res tile drawn from a
// larger font, at the same pen positions (scaled), so nothing reflows.
//
// The renderer asks a TileSource for each map cell or sprite tile before art
// and the filter. The tile it gets back is in the form of indexed art: 8N x 8N
// colour indices 0-3, row-major, unflipped; the renderer applies flips and the
// live palette, so fades and palette effects work as on any other tile.
#pragma once

#include "game/font.h"
#include "text_font.h"
#include "text_records.h"

#include <cstdint>
#include <string>
#include <vector>

namespace cf2::hires::text {

// A source of indexed hi-res tiles (the renderer's registration point).
struct TileSource {
	virtual ~TileSource() = default;
	// `bytes` = the tile's 16 bytes as the renderer sees them (VRAM 0xA000 +
	// 16 * tile at that line). Fills `out` (8N * 8N indices) and returns true,
	// or returns false: the renderer draws the tile its usual way.
	virtual bool tile(uint16_t tile, const uint8_t *bytes, int scale, uint8_t *out) const = 0;
};

class Layer : public TileSource {
public:
	bool enabled = true;

	// The pack's native font chain (l10n::Language::fonts()), for glyphs no
	// hi-res font has. Not owned.
	void set_native(const game::font::Chain *chain) { m_native = chain; }
	void add_font(HiFont f);
	const std::vector<HiFont> &fonts() const { return m_fonts; }

	// Reads the language file's "hires_fonts" (absent: ["cf2hi16"], which is
	// skipped quietly if not found; [] = none) and loads them.
	bool load_pack(const std::string &pack_path, std::string *err);
	// Where a hi-res font name resolves, as "fonts" in language files: a
	// path (has '/' or ends in .hexhi) relative to the pack's folder, else
	// <pack dir>/../third_party/NAME/NAME.hexhi, then <pack dir>/NAME.hexhi.
	static std::string find_font(const std::string &pack_path, const std::string &name, std::string *tried);

	bool tile(uint16_t tile, const uint8_t *bytes, int scale, uint8_t *out) const override;

	// Draws cell `cell` of `run` at scale N into `out` (8N * 8N indices).
	void draw_cell(const Run &run, int cell, int scale, uint8_t *out) const;

	// The hi-res glyph `cp` is drawn with at scale N, and its pixel factor
	// (N / the font's scale); nullptr = none (the native glyph is used).
	const HiGlyph *pick(char32_t cp, int scale, int &factor) const;

private:
	std::vector<HiFont> m_fonts;  // kept sorted by scale, largest first
	const game::font::Chain *m_native = nullptr;
};

// The 1-bit mask `in` (w x h, row-major) upscaled N times: Scale2x (EPX) steps
// for N = 2, 4, 8, nearest otherwise. Out: (w * N) x (h * N).
std::vector<uint8_t> scale_mask(const std::vector<uint8_t> &in, int w, int h, int scale);

} // namespace cf2::hires::text
