// SPDX-License-Identifier: MIT
// Translations: loads a language file (docs/l10n.md) and lets the game show
// its strings instead of the ROM's.
//
// Design (docs/notes-l10n.md has the evidence):
//   - Every translated string is encoded into the game's own byte encoding
//     (l10n_tags.h), with its glyphs numbered 0x300-0x7FF, and placed in an
//     overlay: an image the frontend maps at CPU 0x800000, the second flash
//     chip's space, which CF2 (a 16 Mbit cartridge) never uses. ROM code that
//     walks a string byte by byte (the dialogue box, cont_20573D / 0x205875)
//     therefore reads the translation like any ROM string.
//   - remap(): the CPU address of a ROM string start -> its translation in the
//     overlay. The readable text code calls it where a string address enters
//     it (string_address, the renderer entries, inserted names, the yes/no
//     label): hook points 1 and 4 of docs/notes-game.md.
//   - glyph_tile(): the tile of a translation glyph, for text::draw_glyph
//     (hook point 3). ROM glyphs 0x000-0x2EF are unchanged.
// With no language active (Japanese, the default) both are no-ops, so the
// game is unchanged. A language needs the readable text routines installed
// (cf2 does that with --lang).
#pragma once

#include "font.h"
#include "l10n_json.h"
#include "l10n_tags.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace cf2::game::l10n {

constexpr uint32_t kOverlayBase = 0x800000;   // CPU address of the overlay
constexpr uint32_t kOverlayMax = 0x200000;    // the second chip's space: 2 MiB

struct Report {
	int translated = 0;    // keys with a translation in the overlay
	int empty = 0;         // keys left empty (the ROM text is shown)
	int failed = 0;        // keys that could not be encoded (the ROM text is shown)
	std::vector<std::string> messages;  // one per failed or unknown key, and missing characters
};

class Language {
public:
	// Loads `path` (UTF-8 JSON) and the font it names, and builds the overlay
	// for `rom` (the cartridge image, file offset 0 = CPU 0x200000). Keys that
	// fail are reported and keep the ROM text; false only when the file or the
	// font cannot be read at all.
	bool load(const std::string &path, const std::vector<uint8_t> &rom, std::string *err);
	// The same from a parsed document and a loaded font (tests).
	bool build(const Json &doc, const font::Font &font, const std::vector<uint8_t> &rom, std::string *err);

	const std::string &code() const { return m_code; }
	const std::string &name() const { return m_name; }
	const Report &report() const { return m_report; }
	const std::vector<uint8_t> &overlay() const { return m_overlay; }
	size_t glyph_count() const { return m_glyphs.size(); }

	// The overlay address of the translation of the string at ROM CPU address
	// `addr`, or `addr` when it has none.
	uint32_t remap(uint32_t addr) const;
	// The tile of translation glyph `glyph` (0x300-0x7FF), or nullptr.
	const font::Tile *glyph_tile(uint16_t glyph) const { return m_glyphs.tile(glyph); }

private:
	std::string m_code, m_name;
	font::Font m_font;
	GlyphTable m_glyphs;
	std::vector<uint8_t> m_overlay;
	std::unordered_map<uint32_t, uint32_t> m_remap;
	Report m_report;

	bool add(const std::string &key, const std::string &text, const std::vector<uint8_t> &rom);
};

// The language the readable text code uses; nullptr = the ROM's own text.
const Language *active();
void set_active(const Language *lang);

// Hooks for src/game/text*.cpp.
inline uint32_t remap(uint32_t addr)
{
	const Language *l = active();
	return l ? l->remap(addr) : addr;
}
inline const font::Tile *glyph_tile(uint16_t glyph)
{
	const Language *l = active();
	return l && glyph >= kLangGlyphFirst ? l->glyph_tile(glyph) : nullptr;
}

// The overlay padded to the second flash chip's size (0xFF fill), for the
// frontend to attach as chip 1 *after* the machine's reset, so the BIOS still
// reports a single 16 Mbit chip to the game (RAM 0x6C59 = 0).
std::vector<uint8_t> chip_image(const Language &lang);

// Fixed strings in the program that a language file may translate
// ("code.XXXXXX" keys): CPU address and the tiles they are drawn into.
struct CodeString {
	uint32_t addr;
	int tiles;
};
const std::vector<CodeString> &code_strings();

} // namespace cf2::game::l10n
