// SPDX-License-Identifier: MIT
// Language packs: loads a language file (docs/l10n.md) and lets the game show
// its strings instead of the ROM's.
//
// Design (docs/notes-l10n.md has the evidence):
//   - Every translated string is encoded into the game's own byte encoding
//     (l10n_tags.h), its characters as two-byte codes, and placed in an
//     overlay: an image the frontend maps at CPU 0x800000, the second flash
//     chip's space, which CF2 (a 16 Mbit cartridge) never uses. ROM code that
//     walks a string byte by byte therefore reads the translation like any
//     ROM string.
//   - remap(): the CPU address of a ROM string start -> its translation in the
//     overlay. The readable text code calls it where a string address enters
//     it (the renderer entries, inserted names, the yes/no label);
//     remap_lookup() is the variant for text::string_address, which leaves the
//     strings the game copies into saved RAM (the speaker names, ids 3000-3099)
//     at their ROM address so the save keeps the game's own bytes.
//   - The renderer (text_render.cpp) lays out and draws overlay strings with the
//     pack's fonts (l10n_layout.h) straight into the tiles the game gave the
//     text area. Nothing else in character RAM is touched, and there is no
//     per-language glyph table to run out of.
//   - ram_lookup(): a string in RAM that the game copied from the ROM (the
//     opponent's name) or built from pieces (a deck's label) -> the
//     translation to draw instead; RAM itself is never changed.
// With no language active (Japanese, the default) every hook is a no-op, so
// the game is unchanged. A language needs the readable text routines installed
// (cf2 does that with --lang).
#pragma once

#include "bus.h"
#include "font.h"
#include "l10n_json.h"
#include "l10n_tags.h"
#include "layout.h"
#include "menu.h"
#include "name_entry.h"

#include <cstdint>
#include <map>
#include <set>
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

// How a pack writes the numbers the game inserts ({num}, {num:24}).
struct NumberFormat {
	bool on = false;            // false: the ROM's own digits, one tile each
	std::u32string digits;      // the ten digits 0-9, in the pack's fonts
	std::u32string group;       // separator between digit groups ("" = none)
	int group_size = 3;
};

// A string the game builds in RAM: `suffix` (ROM glyph bytes the program
// appends) after a variable piece. A pack translates it as key `key` with
// {part} where the piece goes (docs/l10n.md, "Strings in RAM").
struct RamFormat {
	const char *key;
	std::vector<uint8_t> suffix;
	const char *what;
};
const std::vector<RamFormat> &ram_formats();

// A RAM string matched by ram_lookup().
struct RamMatch {
	uint32_t text = 0;       // overlay address of the translation to draw
	uint32_t part = 0;       // {part}: RAM address of the variable piece
	uint8_t part_len = 0;    //         and its length in bytes
};

class Language {
public:
	// Loads `path` (UTF-8 JSON) and the fonts it names, and builds the overlay
	// for `rom` (the cartridge image, file offset 0 = CPU 0x200000). Keys that
	// fail are reported and keep the ROM text; false only when the file or a
	// font cannot be read at all.
	bool load(const std::string &path, const std::vector<uint8_t> &rom, std::string *err);
	// The same from a parsed document and loaded fonts (tests).
	bool build(const Json &doc, const font::Chain &fonts, const std::vector<uint8_t> &rom, std::string *err);

	const std::string &code() const { return m_code; }
	const std::string &name() const { return m_name; }
	const Report &report() const { return m_report; }
	const std::vector<uint8_t> &overlay() const { return m_overlay; }
	const font::Chain &fonts() const { return m_fonts; }
	const NumberFormat &numbers() const { return m_numbers; }
	size_t char_count() const { return m_chars.size(); }  // distinct characters

	// The overlay address of the translation of the string at ROM CPU address
	// `addr`, or `addr` when it has none.
	uint32_t remap(uint32_t addr) const;
	// remap() for text::string_address: the strings the game copies into RAM
	// stay at their ROM address.
	uint32_t remap_lookup(uint32_t addr) const;
	static bool in_overlay(uint32_t addr) { return (addr & 0xFFFFFF) >= kOverlayBase && (addr & 0xFFFFFF) < kOverlayBase + kOverlayMax; }
	// The character whose code starts at overlay address `addr` (0 = none).
	char32_t char_at(uint32_t addr) const;
	// The character of character glyph `glyph` (0x300-0x6FF) when the code was
	// read from somewhere other than the overlay (a copy in RAM): exact for the
	// first 0x400 characters of the language.
	char32_t char_of_glyph(uint16_t glyph) const;
	// A translation for the string at RAM address `addr`: one the game copied
	// from a translated ROM string, or a RamFormat. False when there is none.
	bool ram_lookup(Bus &bus, uint32_t addr, RamMatch &out) const;

	// --- layout (docs/l10n.md "Layout") ---------------------------------------
	// The pack's "layout" object (all ROM values when it has none or it was
	// refused: the reason is in report().messages). set_active() makes it the
	// active layout table.
	const layout::Table &layout() const { return m_layout; }
	bool has_layout() const { return m_layout.any_changed(); }
	// The label widths of a translated menu that the layout laid out, by the
	// overlay address of its first item record (RAM 0x4174 holds it while the
	// menu is up); nullptr for any other menu.
	const std::vector<uint8_t> *menu_widths(uint32_t first_item) const;
	// Menus the layout changed (text id), for tools and check output.
	const std::vector<int> &laid_out_menus() const { return m_laid_out; }

	// The pack's "name_entry" object (docs/l10n.md "Name entry"), or nullptr:
	// then the ROM's name entry grid and the game's own name bytes.
	const name_entry::Pack *names() const { return m_has_names ? &m_names : nullptr; }

private:
	// A translated string with a menu record: where its items are in the overlay.
	struct MenuString {
		int id = 0;
		uint32_t at = 0;                 // overlay address of the string
		std::vector<uint32_t> label;     // offset of each item's label
		menu::Menu record;               // as the translation gives it
		std::vector<int> tiles;          // each label's tiles (inserts at their nominal width)
	};
	layout::Table m_layout;
	std::vector<MenuString> m_menu_strings;
	std::unordered_map<uint32_t, std::vector<uint8_t>> m_menu_width;
	std::vector<int> m_laid_out;
	void read_layout(const Json &doc);
	void note_menu(int id, uint32_t at, const std::vector<Token> &toks, const Encoded &enc);
	void lay_out_menus();

	std::string m_code, m_name;
	font::Chain m_fonts;
	CharTable m_chars;
	NumberFormat m_numbers;
	std::vector<uint8_t> m_overlay;
	std::vector<char32_t> m_cp_at;  // per overlay byte: the character whose code starts there
	std::unordered_map<uint32_t, uint32_t> m_remap;
	std::set<uint32_t> m_keep_rom;  // ROM addresses remap_lookup() leaves alone
	std::unordered_map<std::string, uint32_t> m_by_bytes;  // ROM bytes of a translated string -> translation
	std::vector<std::pair<const RamFormat *, uint32_t>> m_formats;  // translated RamFormats
	Report m_report;
	name_entry::Pack m_names;  // name entry (names worker)
	bool m_has_names = false;

	bool add(const std::string &key, const std::string &text, const std::vector<uint8_t> &rom);
	bool read_numbers(const Json &doc, std::string *err);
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
inline uint32_t remap_lookup(uint32_t addr)
{
	const Language *l = active();
	return l ? l->remap_lookup(addr) : addr;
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

// What the text renderer did, for checks (cf2-l10n-shot --audit). Off unless
// a tool turns it on; it never changes what is drawn.
struct Audit {
	bool on = false;
	uint64_t cells = 0;        // tiles written by the text renderer
	uint64_t violations = 0;   // ... outside the area the caller gave (must stay 0)
	std::set<uint16_t> tiles;  // tile numbers written
	struct Source {
		uint64_t draws = 0;
		std::vector<uint8_t> bytes;  // a RAM source's first 24 bytes when first seen
	};
	// Sources drawn with the ROM's own glyphs while a language is active
	// (untranslated text; tools/l10n/audit.py names them).
	std::map<uint32_t, Source> rom_text;
	void cell(uint16_t tile, bool inside);
	void rom_source(Bus &bus, uint32_t src);
};
Audit &audit();

} // namespace cf2::game::l10n
