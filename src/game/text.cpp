// SPDX-License-Identifier: MIT
// Text: string table, glyph drawing, the insert-argument list. The renderer is
// in text_render.cpp.
#include "text.h"

#include "hires/text_records.h"
#include "l10n.h"

namespace cf2::game::text {

uint32_t string_address(Bus &bus, uint16_t id)
{
	bus.charge(29);
	// l10n hook 1: a translated string lives in the overlay (no-op without a
	// language); names the game copies into saved RAM keep their ROM address.
	return l10n::remap_lookup(bus.read32(kStringTable + 4u * id));
}

// The ROM computes 16n in 16 bits and adds it as a signed offset; every glyph
// number in real text is below 0x800, where that is plain 16n.
uint32_t glyph_address(uint16_t glyph)
{
	const int16_t offset = int16_t(uint16_t(glyph << 4));
	return kFontGlyphs + uint32_t(int32_t(offset));
}

namespace {

// One 8-pixel row of a tile: pixel 0 (leftmost) in bits 15-14 ... pixel 7 in
// bits 1-0. Pixels whose colour has bit 1 set (ink, 2-3) become `ink`; the
// others (paper, 0-1) become `paper`.
uint16_t recolour_row(uint16_t row, Colours c)
{
	uint16_t out = 0;
	for (int px = 0; px < 8; ++px) {
		const int shift = 14 - 2 * px;
		const bool ink = ((row >> shift) & 2) != 0;
		out = uint16_t(out | ((ink ? c.ink : c.paper) & 3) << shift);
	}
	return out;
}

// A language's character glyph (0x300-0x6FF) read from a copy outside the
// overlay: the character alone in a tile, from the pack's fonts.
bool char_tile(uint16_t glyph, font::Tile &out)
{
	const l10n::Language *lang = l10n::active();
	if (!lang || glyph < l10n::kCharGlyphFirst)
		return false;
	const char32_t c = lang->char_of_glyph(glyph);
	if (!c) {
		out = font::render_cell(nullptr, nullptr);  // a layout code (07 xx) drawn as a glyph: blank
		return true;
	}
	std::vector<font::Tile> cells;
	font::Strip s;
	s.draw(lang->fonts().glyph_or_fallback(c), cells);
	s.flush(cells);
	out = cells.empty() ? font::render_cell(nullptr, nullptr) : cells[0];
	return true;
}

} // namespace

void draw_tile(Bus &bus, uint32_t dest, const font::Tile &tile, Colours colours)
{
	colours.paper &= 3;
	colours.ink &= 3;
	const bool as_is = colours.paper == 1 && colours.ink == 3;
	for (uint32_t row = 0; row < 8; ++row) {
		const uint16_t bits = uint16_t(tile[2 * row] | tile[2 * row + 1] << 8);
		bus.write16(dest + 2 * row, as_is ? bits : recolour_row(bits, colours));
	}
	bus.charge(as_is ? 95 : 915);
}

void draw_glyph(Bus &bus, uint32_t dest, uint16_t glyph, Colours colours)
{
	// l10n hook 3: a language's character code met outside the overlay (no-op without a language)
	font::Tile own;
	hires::text::Records &rec = hires::text::records();  // hi-res text draw records (observation only)
	const uint16_t tile = uint16_t(((dest & 0xFFFF) - kCharRam) / 16);
	if (glyph >= l10n::kCharGlyphFirst && char_tile(glyph, own)) {
		if (rec.on)  // one character alone in its tile, at pen 0 (char_tile)
			if (const char32_t c = l10n::active()->char_of_glyph(glyph)) {
				const font::Chain &fonts = l10n::active()->fonts();
				const char32_t drawn = fonts.find(c) ? c : fonts.find(U'?') ? U'?' : 0;
				const auto run = rec.begin_run(colours.paper, colours.ink);
				if (drawn) {
					const font::Glyph &g = fonts.glyph_or_fallback(drawn);
					run->glyphs.push_back({ drawn, 0, g.advance, g.left, g.width });
				}
				rec.cell(run, tile, hires::text::recoloured(own, colours.paper, colours.ink));
			}
		return draw_tile(bus, dest, own, colours);
	}
	if (rec.on)  // a ROM glyph is not pack text
		rec.forget(tile);
	const uint32_t src = glyph_address(glyph);
	colours.paper &= 3;
	colours.ink &= 3;
	// The font is drawn in paper 1 / ink 3; those colours copy the glyph as it is.
	const bool as_is = colours.paper == 1 && colours.ink == 3;
	for (uint32_t row = 0; row < 8; ++row) {
		const uint16_t bits = bus.read16(src + 2 * row);
		bus.write16(dest + 2 * row, as_is ? bits : recolour_row(bits, colours));
	}
	bus.charge(as_is ? 95 : 915);
}

bool TextArgs::next(uint16_t &value)
{
	m_bus.charge(20);
	if (count == 0)
		return false;
	// The offset is a byte offset; the ROM adds it to 0x4140 in 16 bits.
	value = m_bus.read16(uint16_t(kRing + read_offset));
	count = uint8_t(count - 1);
	read_offset = uint16_t((read_offset + 2) & 0x0F);
	m_bus.charge(60);
	return true;
}

bool TextArgs::peek(int ahead, uint16_t &value) const
{
	const uint8_t left = m_bus.read8(0x411C);
	if (ahead >= left)
		return false;
	const uint16_t off = uint16_t((m_bus.read16(0x4118) + 2 * ahead) & 0x0F);
	value = m_bus.read16(uint16_t(kRing + off));
	return true;
}

} // namespace cf2::game::text
