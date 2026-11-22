// SPDX-License-Identifier: MIT
// Text: string table, glyph drawing, the insert-argument list. The renderer is
// in text_render.cpp.
#include "text.h"

#include "l10n.h"

namespace cf2::game::text {

uint32_t string_address(Bus &bus, uint16_t id)
{
	bus.charge(29);
	// l10n hook 1: a translated string lives in the overlay (no-op without a language)
	return l10n::remap(bus.read32(kStringTable + 4u * id));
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

} // namespace

void draw_glyph(Bus &bus, uint32_t dest, uint16_t glyph, Colours colours)
{
	const uint32_t src = glyph_address(glyph);
	// l10n hook 3: glyphs 0x300+ of a translation come from its font (no-op without a language)
	const font::Tile *own = l10n::glyph_tile(glyph);
	colours.paper &= 3;
	colours.ink &= 3;
	// The font is drawn in paper 1 / ink 3; those colours copy the glyph as it is.
	const bool as_is = colours.paper == 1 && colours.ink == 3;
	for (uint32_t row = 0; row < 8; ++row) {
		const uint16_t bits = own ? uint16_t((*own)[2 * row] | (*own)[2 * row + 1] << 8) : bus.read16(src + 2 * row);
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

} // namespace cf2::game::text
