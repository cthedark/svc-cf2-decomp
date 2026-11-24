// SPDX-License-Identifier: MIT
// The tile text renderer (ROM 0x205FE2 and the routines it uses).
//
// Behaviour follows the ROM routine exactly, including its corner cases, since
// the rest of the game (cursor code, window code) relies on the variables and
// registers it leaves. Evidence: docs/notes-game.md.
//
// Language packs (src/game/l10n.h): a string in the overlay, or a RAM string
// that matches a translation, is drawn by the "pack path" below instead: its
// characters are laid out with the pack's fonts (l10n_layout.h: proportional
// widths, word wrap, per-character breaks for CJK) and packed into the tiles of
// the area the caller gave, from `dest` on, never more than `capacity` of them.
// Control codes, prompts, menus and inserts behave as in the ROM path, and a
// row break the layout makes acts like a {br} there, so the dialogue box, the
// window code and the cursor code see the same results they would for a ROM
// string. Without a language the pack path never runs.
#include "text_render.h"

#include "cards.h"
#include "hires/text_records.h"
#include "l10n.h"
#include "layout.h"
#include "names.h"

#include <algorithm>
#include <vector>

namespace cf2::game::text {

namespace {

// ROM data the prompt and choice codes use.
constexpr uint32_t kYesNoLabel = 0x206199;     // "     はい    いいえ" (glyph bytes, 0-terminated)
constexpr uint32_t kYesNoLabelAlt = 0x2061A7;  // the same, laid out for the second prompt layout
constexpr int kYesNoTiles = 13, kYesNoAltTiles = 10;  // their lengths ("no" at column 10 / 7)
constexpr uint32_t kYesNoItems[2][2] = {       // [alt_prompt][layout == 2] item records for the cursor code
	{ 0x2061BE, 0x2061B2 },
	{ 0x2061D6, 0x2061CA },
};
constexpr uint32_t kChoice2Items = 0x206356, kChoice2ItemsLower = 0x206362, kChoice3Items = 0x20636E;
constexpr uint8_t kFirstMenuTile = 10;  // prompts, choices and menus draw from tile 10 of the window

// Per-character cost estimates (CPU states) on top of the glyph itself.
constexpr int kCharCost = 45, kInsertCost = 150, kMenuItemCost = 200;

constexpr uint32_t kRamEnd = 0x200000;  // below: RAM and I/O; a source there may be a copy of a translated string

using l10n::Piece;

// names worker: the pieces of a typed name's characters (names::typed).
std::vector<Piece> typed_pieces(const std::u32string &chars)
{
	std::vector<Piece> out;
	for (char32_t c : chars) {
		Piece pc;
		pc.kind = c == U' ' ? Piece::Space : Piece::Char;
		pc.cp = c;
		out.push_back(pc);
	}
	return out;
}

class Renderer {
public:
	Renderer(Bus &bus, TextArea &area) : m_bus(bus), m_a(area), m_win(bus), m_lang(l10n::active()) {}

	TextResult text(uint32_t src);
	TextResult plain(uint32_t src);
	TextStatus name(uint32_t &src);

private:
	Bus &m_bus;
	TextArea &m_a;
	TextWindow m_win;
	const l10n::Language *m_lang;  // the active language pack, or nullptr
	l10n::RamMatch m_part;          // the RAM string being drawn through a RamFormat ({part})

	uint8_t byte(uint32_t &p) { return m_bus.read8(p++); }
	bool full() const { return m_a.count >= m_a.capacity; }
	uint16_t tile_index() const { return uint16_t(((m_a.dest & 0xFFFF) - kCharRam) / 16); }

	void put_glyph(uint16_t glyph)
	{
		l10n::audit().cell(tile_index(), m_a.count < m_a.capacity);
		draw_glyph(m_bus, m_a.dest, glyph, m_a.colours);
		m_a.dest += 16;
		++m_a.column;
		++m_a.count;
		m_bus.charge(kCharCost);
	}
	// Reads a glyph whose first byte `c` has been read: 01-07 start a two-byte glyph.
	uint16_t glyph_of(uint8_t c, uint32_t &p)
	{
		if (c >= PAGE1 && c <= PAGE_LAST)
			return uint16_t(c << 8 | byte(p));
		return c;
	}
	// After the area filled up: what the string does next.
	TextResult stop_full(uint32_t p, uint8_t width)
	{
		const uint8_t next = m_bus.read8(p);
		if (next == END)
			return { p, TEXT_END, width };
		if (next == NEWLINE)
			return { p + 1, TEXT_FULL_AT_BREAK, width };
		return { p, TEXT_FULL, width };
	}

	bool line_break(uint32_t p, TextResult &out);
	void insert(uint8_t code);
	void insert_string(uint32_t src);
	void number(uint32_t value);
	bool label(uint32_t &p, uint8_t limit);
	TextResult yes_no(uint32_t p, uint8_t cursor);
	void yes_no_words(uint32_t q, int yes_x, int no_x, int rom_tiles);
	TextResult choices(uint32_t p, uint8_t n);
	TextResult menu(uint32_t p);

	// --- the pack path ---------------------------------------------------------
	enum class Ctx {
		Text,   // a main-table string: stops at 00, 0B and the prompt/choice/menu codes
		Label,  // a choice or menu item label: stops at 00 and 0B
		Name,   // a name or plain string: stops at 00 only; 10 inserts the player's name
	};
	struct Run {
		std::vector<Piece> pieces;
		uint32_t stop = 0;  // address of the byte that ended the run
	};
	bool pack(uint32_t p) const { return m_lang && l10n::Language::in_overlay(p); }
	bool from_ram(uint32_t &p, l10n::RamMatch &m) const;
	Run decode(uint32_t p, Ctx ctx, const l10n::RamMatch &part, int depth = 0);
	int insert_tiles(uint8_t code, int &ahead, int depth);
	int name_tiles(uint32_t src, int depth);
	int number_tiles(uint32_t value);
	std::vector<Piece> number_pieces(uint32_t value) const;
	int room() const;
	void put_tile(const font::Tile &t);
	bool put_cells(const std::vector<font::Tile> &cells);
	bool draw_pieces(const Run &r, size_t begin, size_t end, uint32_t &stopped);
	TextResult text_pack(uint32_t p);
	TextStatus name_pack(uint32_t &p);
	// A name the player typed with the pack (names::typed): drawn with the
	// pack's characters, clipped to the room left; `p` goes past its 00.
	bool typed_name(uint32_t &p, TextStatus &st);
	bool label_pack(uint32_t &p, uint8_t limit);
	void draw_part();
	std::shared_ptr<hires::text::Run> m_run;  // hi-res text: the run put_tile() adds to (records on only)
};

TextResult Renderer::text(uint32_t p)
{
	if (m_lang) {
		TextStatus st;
		if (typed_name(p, st))  // names worker: a typed name (the name entry buffer)
			return { p, st, m_a.count };
		if (pack(p))
			return text_pack(p);
		if (from_ram(p, m_part))
			return text_pack(p);
		l10n::audit().rom_source(m_bus, p);
	}
	for (;;) {
		const uint8_t c = byte(p);
		if (c >= FIRST_GLYPH || c == 0x0F) {  // 0F is not a control code: drawn as glyph 0x0F
			put_glyph(c);
		} else if (c == END) {
			return { p, TEXT_END, m_a.count };
		} else if (c == NEWLINE) {
			TextResult r;
			if (line_break(p, r))
				return r;
			continue;  // (a line break checks for a full area itself)
		} else if (c <= PAGE_LAST) {
			put_glyph(glyph_of(c, p));
		} else if (c >= INSERT_FIRST) {
			insert(c);
		} else if (c == YES_NO || c == YES_NO_DEFAULT_NO) {
			return yes_no(p, c == YES_NO ? 0 : 1);
		} else if (c == MENU) {
			return menu(p);
		} else if (c == CHOICE2 || c == CHOICE3) {
			return choices(p, c == CHOICE2 ? 2 : 3);
		} else {  // SPEAKER: the speaker byte is for the dialogue code, not drawn
			++p;
		}
		if (full())
			return stop_full(p, m_a.count);
	}
}

// Code 0B: pads the current row with empty tiles and starts the next one. A
// line break at the start of a row (column 0) leaves a whole empty row.
// Returns true when drawing stops here.
bool Renderer::line_break(uint32_t p, TextResult &out)
{
	while (m_a.column > m_a.row_width)
		m_a.column = uint8_t(m_a.column - m_a.row_width);
	const uint8_t before = m_a.count;
	if (m_a.column != m_a.row_width) {
		const uint8_t pad = uint8_t(m_a.row_width - m_a.column);
		m_a.count = uint8_t(m_a.count + pad);
		// the ROM steps the low 16 bits of the destination only
		m_a.dest = (m_a.dest & 0xFFFF0000u) | uint16_t(m_a.dest + 16u * pad);
	}
	m_a.column = 0;
	m_bus.charge(kCharCost);
	if (m_a.count == m_a.capacity) {
		out = { p, TEXT_FULL_AT_BREAK, before };
		return true;
	}
	if (m_a.count > m_a.capacity) {
		out = stop_full(p, m_a.count);
		return true;
	}
	return false;
}

// Codes 10-1F. Each takes what it needs from the argument list; with no
// argument left it inserts nothing.
void Renderer::insert(uint8_t code)
{
	m_bus.charge(kInsertCost);
	TextArgs args(m_bus);
	uint16_t arg = 0;
	switch (Insert(code)) {
	case Insert::PlayerName:
		insert_string(kPlayerName);
		break;
	case Insert::OpponentName:
		insert_string(kOpponentName);
		break;
	case Insert::CardName:
		if (args.next(arg))
			insert_string(cards::record_address(m_bus, arg) + cards::NAME);
		break;
	case Insert::CardAbility:
		if (args.next(arg))
			insert_string(cards::record_address(m_bus, arg) + cards::ABILITY_NAME);
		break;
	case Insert::RamString:
		if (args.next(arg))
			insert_string(arg);
		break;
	case Insert::String:
		if (args.next(arg))
			insert_string(string_address(m_bus, arg));
		break;
	case Insert::String3300:
		if (args.next(arg))
			insert_string(string_address(m_bus, uint16_t(kIdsInsert16 + (arg & 0xFF))));
		break;
	case Insert::String3400:
		if (args.next(arg))
			insert_string(string_address(m_bus, uint16_t(kIdsInsert17 + (arg & 0xFF))));
		break;
	case Insert::Number:
		if (args.next(arg))
			number(arg);
		break;
	case Insert::Number24: {
		uint16_t high = 0;
		if (args.next(arg) && args.next(high))
			number(uint32_t(high) << 16 | arg);
		break;
	}
	default:  // 1A-1F: nothing
		break;
	}
}

void Renderer::insert_string(uint32_t src)
{
	src = l10n::remap(src);  // l10n hook 4: translated card names (no-op without a language)
	name(src);
}

// Codes 18/19: a decimal number without leading zeros (at most 8 digits; the
// ROM converts the low 24 bits).
void Renderer::number(uint32_t value)
{
	if (m_lang && m_lang->numbers().on) {  // the pack's digits and grouping
		Run r;
		r.pieces = number_pieces(value);
		const l10n::Fit f = l10n::fit(r.pieces, m_lang->fonts(), m_a.capacity - m_a.count, l10n::Mode::Clip);
		uint32_t stopped = 0;
		if (!f.rows.empty())
			draw_pieces(r, 0, f.rows[0].end, stopped);
		return;
	}
	value &= 0xFFFFFF;
	uint8_t digits[8];
	for (int i = 7; i >= 0; --i) {
		digits[i] = uint8_t(value % 10);
		value /= 10;
	}
	m_bus.charge(600);
	bool started = false;
	for (int i = 0; i < 8; ++i) {
		const bool last = i == 7;
		if (digits[i] == 0 && !started && !last)
			continue;
		started = true;
		put_glyph(uint16_t('0' + digits[i]));  // glyphs 0x30-0x39 are the digits
		// The ROM does not expect a number to fill the area before its last digit:
		// it then returns through the wrong stack slot. Stop drawing instead.
		if (full())
			return;
	}
}

TextStatus Renderer::name(uint32_t &p)
{
	if (m_lang) {
		TextStatus st;
		if (typed_name(p, st))  // names worker: the player's or a deck's typed name
			return st;
		if (pack(p))
			return name_pack(p);
		if (from_ram(p, m_part))
			return name_pack(p);
		l10n::audit().rom_source(m_bus, p);
	}
	for (;;) {
		const uint8_t c = byte(p);
		if (c == END)
			return TEXT_END;
		if (c == uint8_t(Insert::PlayerName)) {
			uint32_t q = kPlayerName;
			name(q);
		} else {
			put_glyph(glyph_of(c, p));
		}
		if (full())
			return m_bus.read8(p) != END ? TEXT_FULL : TEXT_END;
	}
}

// A choice or menu item label: drawn from column 0 with room for `limit`
// tiles. Returns true if the label ended with a line break (more items follow).
bool Renderer::label(uint32_t &p, uint8_t limit)
{
	m_a.capacity = limit;
	m_a.column = 0;
	m_a.count = 0;
	if (pack(p))
		return label_pack(p, limit);
	for (;;) {
		const uint8_t c = byte(p);
		if (c == END)
			return false;
		if (c == NEWLINE)
			return true;
		if (c >= FIRST_GLYPH || c <= PAGE_LAST)
			put_glyph(glyph_of(c, p));
		else if (c >= INSERT_FIRST)
			insert(c);
		// 08-0F (but 0B) in a label send the ROM through a bad table entry; no text has them
		if (full())
			return byte(p) == NEWLINE;
	}
}

// Codes 0C/0D: the yes/no prompt, a fixed label one or two window rows down.
TextResult Renderer::yes_no(uint32_t p, uint8_t cursor)
{
	m_win.choice_count = 2;
	m_win.cursor = cursor;
	m_win.menu_c = 1;
	const bool two_rows = m_win.layout == 2;
	uint8_t row = m_win.width;
	if (!two_rows)
		row = uint8_t(row + m_win.width);
	m_a.dest = tile_address(uint16_t(kFirstMenuTile + row));
	m_win.item_offset[0] = 0;
	m_win.item_offset[1] = 6;
	const bool alt = m_win.alt_prompt != 0;
	m_win.items = kYesNoItems[alt][two_rows];
	// l10n hook 4: a translated label (no-op without a language)
	uint32_t q = l10n::remap(alt ? kYesNoLabelAlt : kYesNoLabel);
	const int yes_x = layout::get(alt ? layout::ALT_YES_X : layout::YES_X);
	const int no_x = layout::get(alt ? layout::ALT_NO_X : layout::NO_X);
	if (layout::active() && (yes_x != layout::fields()[alt ? layout::ALT_YES_X : layout::YES_X].rom ||
	                         no_x != layout::fields()[alt ? layout::ALT_NO_X : layout::NO_X].rom)) {
		// the cursor code puts the cursor at the layout's columns (dialogue.cpp
		// prompt_x), so the two words go there too
		yes_no_words(q, yes_x, no_x, alt ? kYesNoAltTiles : kYesNoTiles);
	} else if (pack(q)) {
		name_pack(q);
	} else {
		for (;;) {
			const uint8_t c = byte(q);
			if (c == END)
				break;
			put_glyph(glyph_of(c, q));
			if (full())
				break;
		}
	}
	return { p, TEXT_YES_NO, m_a.count, cursor ? uint8_t(YES_NO_DEFAULT_NO) : uint8_t(YES_NO) };
}

// The yes/no label with the words at the layout's columns: the label's first
// word ("yes") from column `yes_x`, cut before the "no" cursor cell, its second
// word from column `no_x`, cut at the window row's end; blanks between and up
// to the ROM label's length (`rom_tiles`), so nothing of an earlier label stays.
// A label's words are what its {col:} tags (or, in the ROM's label, its blank
// glyphs 0x40) separate.
void Renderer::yes_no_words(uint32_t q, int yes_x, int no_x, int rom_tiles)
{
	std::vector<std::vector<Piece>> words;
	Run all;
	if (pack(q)) {
		all = decode(q, Ctx::Name, m_part);
		words.emplace_back();
		for (const Piece &pc : all.pieces) {
			if (pc.kind == Piece::Col) {
				words.emplace_back();
				continue;
			}
			if (pc.kind == Piece::Space && words.back().empty())
				continue;
			words.back().push_back(pc);
		}
	} else {
		words.emplace_back();
		for (uint32_t p = q;;) {
			const uint8_t c = byte(p);
			if (c == END)
				break;
			Piece pc;
			pc.kind = Piece::Tiles;
			pc.tiles = 1;
			pc.what = glyph_of(c, p);
			if (pc.what == l10n::kBlankGlyph) {
				if (!words.back().empty())
					words.emplace_back();
				continue;
			}
			words.back().push_back(pc);
		}
	}
	std::vector<std::vector<Piece>> two;
	for (auto &w : words) {
		while (!w.empty() && w.back().kind == Piece::Space)
			w.pop_back();
		if (!w.empty())
			two.push_back(w);
	}
	two.resize(2);
	const int row_end = m_win.width ? int(m_win.width) : rom_tiles;
	const int ends[2] = { no_x - 1, row_end };
	const int starts[2] = { yes_x, no_x };
	const int base = m_a.count;
	auto column = [&]() { return int(m_a.count) - base; };
	for (int k = 0; k < 2; ++k) {
		while (column() < starts[k] && !full())
			put_glyph(l10n::kBlankGlyph);
		const int room = std::max(0, ends[k] - starts[k]);
		if (two[size_t(k)].empty() || room == 0)
			continue;
		Run w;
		w.pieces = two[size_t(k)];
		w.stop = all.stop;
		if (m_lang) {
			const l10n::Fit f = l10n::fit(w.pieces, m_lang->fonts(), std::min(room, m_a.capacity - m_a.count), l10n::Mode::Clip);
			uint32_t stopped = 0;
			if (!f.rows.empty())
				draw_pieces(w, 0, f.rows[0].end, stopped);
		} else {
			for (int i = 0; i < int(w.pieces.size()) && i < room && !full(); ++i)
				put_glyph(w.pieces[size_t(i)].what);
		}
	}
	while (column() < rom_tiles && !full())
		put_glyph(l10n::kBlankGlyph);
}

// Codes 09/0A: the next 2 or 3 lines are choices, one per window row, from
// column 2. A 2-choice list starts one row lower when row 0 has text.
TextResult Renderer::choices(uint32_t p, uint8_t n)
{
	m_win.choice_count = n;
	uint8_t first_row = 0;
	uint8_t slot = 0;  // which width variable the first choice reports to
	uint32_t items = kChoice3Items;
	if (n == 2) {
		items = kChoice2Items;
		slot = 1;
		if (m_win.row0_width != 0) {
			items = kChoice2ItemsLower;
			first_row = m_win.width;
			slot = 0;
		}
	}
	m_win.cursor = 0;
	m_win.menu_c = 1;
	m_win.menu_flags = uint8_t((m_win.menu_flags & 0x7F) | 1);
	// the labels' column: the layout's (the ROM's records and this code: 2)
	const uint8_t x = uint8_t(layout::get(layout::CHOICE_X));
	uint32_t row_dest = tile_address(uint16_t(kFirstMenuTile + uint8_t(first_row + x)));
	m_win.items = items;
	m_win.item_offset[0] = 0;
	m_win.item_offset[1] = 6;
	m_win.item_offset[2] = 12;
	// widths are reported, last choice first, to rows 0, 1, 2 (choice k -> index k + slot)
	const Ref<uint8_t> width_of[4] = { m_win.row2_width, m_win.row2_width, m_win.row1_width, m_win.row0_width };
	for (uint8_t k = n; k > 0; --k) {
		m_a.dest = row_dest;
		m_bus.charge(kMenuItemCost);
		if (!label(p, uint8_t(m_win.width - x)))
			break;
		m_a.count = uint8_t(m_a.count + x);
		width_of[k + slot] = m_a.count;
		row_dest = (row_dest & 0xFFFF0000u) | uint16_t(row_dest + 16u * m_win.width);
	}
	return { p, TEXT_CHOICES, m_win.width, n == 2 ? uint8_t(CHOICE2) : uint8_t(CHOICE3) };
}

// Code 0E: a menu record: header {count, cursor, c, 0B}, then per item
// {x, y, up, down, left, right, label..., 0B}, then 00 (docs/formats.md).
TextResult Renderer::menu(uint32_t p)
{
	const uint8_t count = byte(p);
	const uint8_t cursor = byte(p);
	m_win.choice_count = count;
	if (!(m_win.menu_flags & 0x80))
		m_win.cursor = cursor;
	m_win.menu_flags = uint8_t(m_win.menu_flags & 0x7F);
	m_win.menu_c = byte(p);
	++p;  // the 0B ending the header
	m_win.menu_flags = uint8_t(m_win.menu_flags | 1);
	const uint32_t first = p;
	m_win.items = first;
	// a translated menu the pack's layout laid out: each label gets its width
	const std::vector<uint8_t> *widths = m_lang && pack(first) ? m_lang->menu_widths(first) : nullptr;
	// the menu area: 2 or 4 window rows
	uint8_t area = uint8_t(m_win.width * 2);
	if (m_win.layout != 2)
		area = uint8_t(area * 2);
	m_a.row_width = area;
	const Ref<uint8_t> row_width[3] = { m_win.row0_width, m_win.row1_width, m_win.row2_width };
	const unsigned items = count ? count : 256;  // the ROM's loop counter wraps
	for (unsigned i = 0; i < items; ++i) {
		m_bus.charge(kMenuItemCost);
		m_win.item_offset[uint8_t(i)] = uint8_t(p - first);
		const uint8_t x = byte(p);
		const uint8_t y = byte(p);
		uint8_t row_start = 0;
		if (y != 0)
			row_start = y == 1 ? m_win.width : uint8_t(m_win.width * 2);
		const uint8_t pos = uint8_t(x + row_start);
		if (area <= pos) {
			m_a.column = uint8_t(area - pos);  // (the ROM's room count, left in H)
			break;  // the item would start outside the area
		}
		m_a.dest = tile_address(uint16_t(kFirstMenuTile + pos));
		p += 4;  // up, down, left, right: for the cursor code
		uint8_t limit = uint8_t(area - pos);
		if (widths && i < widths->size())
			limit = std::min(limit, (*widths)[i]);
		if (!label(p, limit))
			break;
		const uint8_t right = uint8_t(x + m_a.count);
		if (y <= 2 && row_width[y] < right)
			row_width[y] = right;
	}
	return { p, TEXT_CHOICES, m_win.width, MENU };
}

TextResult Renderer::plain(uint32_t p)
{
	if (m_lang && (pack(p) || from_ram(p, m_part))) {
		const TextStatus st = name_pack(p);
		return { p, st, m_a.count };
	}
	if (m_lang)
		l10n::audit().rom_source(m_bus, p);
	for (;;) {
		const uint8_t c = byte(p);
		if (c == END)
			return { p, TEXT_END, m_a.count };
		put_glyph(glyph_of(c, p));
		if (full())
			return { p, m_bus.read8(p) == END ? TEXT_END : TEXT_FULL, m_a.count };
	}
}

// --- the pack path -------------------------------------------------------------

// A RAM source that is a copy of a translated string (or a RamFormat): `p`
// becomes the translation to draw.
bool Renderer::from_ram(uint32_t &p, l10n::RamMatch &m) const
{
	if ((p & 0xFFFFFF) >= kRamEnd)
		return false;
	l10n::RamMatch found;
	if (!m_lang->ram_lookup(m_bus, p & 0xFFFFFF, found))
		return false;
	m = found;
	p = found.text;
	return true;
}

// Rows of the area: a row break acts like the ROM's 0B, which pads to
// row_width. An area whose row width is not a usable row (0, or wider than the
// area) has one row: text there is clipped instead of wrapped.
int Renderer::room() const
{
	if (m_a.row_width > 0 && m_a.row_width <= m_a.capacity)
		return m_a.row_width;
	return 0;
}

// The pieces of one run of an overlay string starting at `p`, up to the byte
// that ends the run in context `ctx`. Inserts are measured with the arguments
// they will take (peeked, not taken).
Renderer::Run Renderer::decode(uint32_t p, Ctx ctx, const l10n::RamMatch &part, int depth)
{
	Run r;
	int ahead = 0;
	for (int guard = 0; guard < 4096; ++guard) {
		const uint32_t at = p;
		const uint8_t c = m_bus.read8(p);
		Piece pc;
		pc.pos = at;
		if (c == END) {
			r.stop = at;
			return r;
		}
		if (ctx != Ctx::Name && c == NEWLINE) {
			r.stop = at;
			return r;
		}
		if (ctx == Ctx::Text && (c == CHOICE2 || c == CHOICE3 || c == YES_NO || c == YES_NO_DEFAULT_NO || c == MENU)) {
			r.stop = at;
			return r;
		}
		if (ctx == Ctx::Text && c == SPEAKER) {
			p += 2;
			continue;
		}
		if (c >= PAGE1 && c <= PAGE_LAST) {
			const uint16_t g = uint16_t(c << 8 | m_bus.read8(p + 1));
			p += 2;
			if (g >= l10n::kCharGlyphFirst && g < l10n::kColGlyph) {
				char32_t cp = m_lang->char_at(at);
				if (!cp)
					cp = m_lang->char_of_glyph(g);
				pc.kind = cp == U' ' ? Piece::Space : cp == 0x200B ? Piece::Zwsp : Piece::Char;
				pc.cp = cp;
			} else if (g == l10n::kPartGlyph) {
				pc.kind = Piece::Tiles;
				pc.what = l10n::kPartPiece;
				int n = 0;
				for (uint32_t k = 0; k < part.part_len; ++k) {
					const uint8_t b = m_bus.read8(part.part + k);
					if (b >= PAGE1 && b <= PAGE_LAST)
						++k;
					++n;
				}
				pc.tiles = n;
			} else if (g >= l10n::kColGlyph) {
				pc.kind = Piece::Col;
				pc.tiles = g - l10n::kColGlyph;
			} else {
				pc.kind = Piece::Tiles;
				pc.tiles = 1;
				pc.what = g;
			}
			r.pieces.push_back(pc);
			continue;
		}
		++p;
		if (c >= INSERT_FIRST && c <= INSERT_LAST && (ctx != Ctx::Name || c == uint8_t(Insert::PlayerName))) {
			if (c > uint8_t(Insert::Number24))
				continue;  // 1A-1F insert nothing
			pc.kind = Piece::Tiles;
			pc.what = uint16_t(l10n::kInsertPiece | c);
			pc.tiles = insert_tiles(c, ahead, depth);
			r.pieces.push_back(pc);
			continue;
		}
		if (c >= FIRST_GLYPH || c == 0x0F || ctx == Ctx::Name) {  // a ROM glyph
			pc.kind = Piece::Tiles;
			pc.tiles = 1;
			pc.what = c;
			r.pieces.push_back(pc);
		}
		// any other control byte draws nothing
	}
	r.stop = p;
	return r;
}

int Renderer::insert_tiles(uint8_t code, int &ahead, int depth)
{
	TextArgs args(m_bus);
	uint16_t a = 0, b = 0;
	switch (Insert(code)) {
	case Insert::PlayerName:
		return name_tiles(kPlayerName, depth + 1);
	case Insert::OpponentName:
		return name_tiles(kOpponentName, depth + 1);
	case Insert::CardName:
	case Insert::CardAbility:
		if (!args.peek(ahead++, a))
			return 0;
		return name_tiles(m_bus.read32(cards::kRecordTable + 4u * a) +
		                      (Insert(code) == Insert::CardName ? cards::NAME : cards::ABILITY_NAME),
		                  depth + 1);
	case Insert::RamString:
		if (!args.peek(ahead++, a))
			return 0;
		return name_tiles(a, depth + 1);
	case Insert::String:
	case Insert::String3300:
	case Insert::String3400: {
		if (!args.peek(ahead++, a))
			return 0;
		uint16_t id = a;
		if (Insert(code) == Insert::String3300)
			id = uint16_t(kIdsInsert16 + (a & 0xFF));
		else if (Insert(code) == Insert::String3400)
			id = uint16_t(kIdsInsert17 + (a & 0xFF));
		return name_tiles(l10n::remap_lookup(m_bus.read32(kStringTable + 4u * id)), depth + 1);
	}
	case Insert::Number:
		if (!args.peek(ahead++, a))
			return 0;
		return number_tiles(a);
	case Insert::Number24:
		if (!args.peek(ahead, a) || !args.peek(ahead + 1, b))
			return 0;
		ahead += 2;
		return number_tiles(uint32_t(b) << 16 | a);
	default:
		return 0;
	}
}

// Tiles the name drawer will take for the string at `src` (unlimited room).
int Renderer::name_tiles(uint32_t src, int depth)
{
	if (depth > 4)
		return 0;
	src = l10n::remap(src);
	std::u32string typed;  // names worker: a typed name
	uint32_t typed_tail = 0, typed_end = 0;
	if (m_lang && names::typed(m_bus, src, typed, typed_tail, typed_end))
		return l10n::measure(typed_pieces(typed), m_lang->fonts()) + int(typed_end - 1 - typed_tail);
	l10n::RamMatch m;
	if (!pack(src) && from_ram(src, m)) {
		const Run r = decode(src, Ctx::Name, m, depth + 1);
		return l10n::measure(r.pieces, m_lang->fonts());
	}
	if (pack(src)) {
		const Run r = decode(src, Ctx::Name, m, depth + 1);
		return l10n::measure(r.pieces, m_lang->fonts());
	}
	int n = 0;
	for (uint32_t p = src; n < 255;) {
		const uint8_t c = m_bus.read8(p++);
		if (c == END)
			break;
		if (c == uint8_t(Insert::PlayerName)) {
			n += name_tiles(kPlayerName, depth + 1);
			continue;
		}
		if (c >= PAGE1 && c <= PAGE_LAST)
			++p;
		++n;
	}
	return n;
}

std::vector<Piece> Renderer::number_pieces(uint32_t value) const
{
	const l10n::NumberFormat &nf = m_lang->numbers();
	value &= 0xFFFFFF;
	std::u32string digits;
	do {
		digits.insert(digits.begin(), nf.digits[value % 10]);
		value /= 10;
	} while (value);
	std::vector<Piece> out;
	for (size_t i = 0; i < digits.size(); ++i) {
		if (i > 0 && !nf.group.empty() && (digits.size() - i) % size_t(nf.group_size) == 0)
			for (char32_t g : nf.group) {
				Piece p;
				p.cp = g;
				out.push_back(p);
			}
		Piece p;
		p.cp = digits[i];
		out.push_back(p);
	}
	return out;
}

int Renderer::number_tiles(uint32_t value)
{
	if (m_lang->numbers().on)
		return l10n::measure(number_pieces(value), m_lang->fonts());
	value &= 0xFFFFFF;
	int n = 1;
	while (value >= 10) {
		value /= 10;
		++n;
	}
	return n;
}

void Renderer::put_tile(const font::Tile &t)
{
	l10n::audit().cell(tile_index(), m_a.count < m_a.capacity);
	if (m_run)  // hi-res text draw record (observation only)
		hires::text::records().cell(m_run, tile_index(), hires::text::recoloured(t, m_a.colours.paper, m_a.colours.ink));
	draw_tile(m_bus, m_a.dest, t, m_a.colours);
	m_a.dest += 16;
	++m_a.column;
	++m_a.count;
	m_bus.charge(kCharCost);
}

// Writes the cells a strip handed out; false (and nothing more written) once
// the area is full.
bool Renderer::put_cells(const std::vector<font::Tile> &cells)
{
	for (const font::Tile &t : cells) {
		if (full())
			return false;
		put_tile(t);
	}
	return true;
}

// The {part} of a RamFormat: the RAM bytes in the ROM's glyphs.
void Renderer::draw_part()
{
	std::u32string chars;  // names worker: a deck name typed with the pack
	uint32_t tail = 0, end = 0;
	if (names::typed(m_bus, m_part.part, chars, tail, end) && tail == m_part.part + m_part.part_len) {
		Run r;
		r.pieces = typed_pieces(chars);
		r.stop = tail;
		const l10n::Fit f = l10n::fit(r.pieces, m_lang->fonts(), m_a.capacity - m_a.count, l10n::Mode::Clip);
		uint32_t stopped = 0;
		if (!f.rows.empty())
			draw_pieces(r, 0, f.rows[0].end, stopped);
		return;
	}
	for (uint32_t p = m_part.part, end = m_part.part + m_part.part_len; p < end && !full();)
		put_glyph(glyph_of(byte(p), p));
}

// Draws pieces [begin, end) of `r`. False when the area filled up first;
// `stopped` is then the position of the first piece not (completely) drawn.
bool Renderer::draw_pieces(const Run &r, size_t begin, size_t end, uint32_t &stopped)
{
	const font::Chain &fonts = m_lang->fonts();
	font::Strip strip;
	std::vector<font::Tile> cells;
	// hi-res text draw records (observation only; docs/upscale.md "Hi-res text"):
	// one run per strip segment, glyph x from the segment's first cell
	hires::text::Records &rec = hires::text::records();
	struct RunScope {
		std::shared_ptr<hires::text::Run> &cur, saved;
		~RunScope() { cur = saved; }
	} run_scope{ m_run, m_run };
	m_run = nullptr;
	int run_cells = 0;
	auto record = [&](const font::Glyph *g, char32_t cp) {
		if (!rec.on)
			return;
		if (!m_run)
			m_run = rec.begin_run(m_a.colours.paper, m_a.colours.ink);
		if (g)
			m_run->glyphs.push_back({ cp, int16_t(run_cells * 8 + strip.pen()), g->advance, g->left, g->width });
	};
	auto flush = [&]() {
		cells.clear();
		strip.flush(cells);
		const bool ok = put_cells(cells);
		m_run = nullptr;
		run_cells = 0;
		return ok;
	};
	for (size_t k = begin; k < end; ++k) {
		const Piece &pc = r.pieces[k];
		stopped = pc.pos;
		cells.clear();
		switch (pc.kind) {
		case Piece::Char: {
			const font::Glyph &g = fonts.glyph_or_fallback(pc.cp);
			const char32_t drawn = fonts.find(pc.cp) ? pc.cp : fonts.find(U'?') ? U'?' : 0;
			record(drawn ? &g : nullptr, drawn);
			strip.draw(g, cells);
			run_cells += int(cells.size());
			if (!put_cells(cells))
				return false;
			break;
		}
		case Piece::Space:
			record(nullptr, 0);
			strip.skip(fonts.glyph_or_fallback(pc.cp).advance, cells);
			run_cells += int(cells.size());
			if (!put_cells(cells))
				return false;
			break;
		case Piece::Zwsp:
			break;
		case Piece::Tiles:
			if (!flush())
				return false;
			if (full() && pc.tiles > 0)
				return false;
			if (pc.what & l10n::kInsertPiece)
				insert(uint8_t(pc.what & 0xFF));
			else if (pc.what == l10n::kPartPiece)
				draw_part();
			else
				put_glyph(pc.what);
			break;
		case Piece::Col:
			if (!flush())
				return false;
			while (m_a.column < pc.tiles && !full())
				put_glyph(l10n::kBlankGlyph);
			break;
		}
	}
	stopped = end < r.pieces.size() ? r.pieces[end].pos : r.stop;
	return flush();
}

TextResult Renderer::text_pack(uint32_t p)
{
	const font::Chain &fonts = m_lang->fonts();
	for (;;) {
		const Run r = decode(p, Ctx::Text, m_part);
		const int rows = room();
		const l10n::Fit f = rows ? l10n::fit(r.pieces, fonts, rows, l10n::Mode::Wrap, m_a.column)
		                         : l10n::fit(r.pieces, fonts, m_a.capacity - m_a.count, l10n::Mode::Clip);
		for (size_t ri = 0; ri < f.rows.size(); ++ri) {
			uint32_t stopped = r.stop;
			if (!draw_pieces(r, f.rows[ri].begin, f.rows[ri].end, stopped))
				return stop_full(stopped, m_a.count);
			if (ri + 1 < f.rows.size()) {  // a row break: like a 0B before the next row
				TextResult res;
				if (line_break(r.pieces[f.rows[ri + 1].begin].pos, res))
					return res;
			}
		}
		if (f.clipped) {  // the rest of the line does not fit this one-row area
			const size_t next = f.rows.empty() ? 0 : f.rows[0].end;
			return stop_full(next < r.pieces.size() ? r.pieces[next].pos : r.stop, m_a.count);
		}
		p = r.stop;
		const uint8_t c = byte(p);
		if (c == END)
			return { p, TEXT_END, m_a.count };
		if (c == NEWLINE) {
			// An area with no row width has no next row (the ROM's 0B would loop
			// for ever there): the text goes on in the caller's next area.
			if (m_a.row_width == 0)
				return { p, TEXT_FULL_AT_BREAK, m_a.count };
			TextResult res;
			if (line_break(p, res))
				return res;
			continue;
		}
		if (c == YES_NO || c == YES_NO_DEFAULT_NO)
			return yes_no(p, c == YES_NO ? 0 : 1);
		if (c == MENU)
			return menu(p);
		return choices(p, c == CHOICE2 ? 2 : 3);
	}
}

// A name or plain string from the pack: clipped to the room left in the area.
TextStatus Renderer::name_pack(uint32_t &p)
{
	const Run r = decode(p, Ctx::Name, m_part);
	const l10n::Fit f = l10n::fit(r.pieces, m_lang->fonts(), m_a.capacity - m_a.count, l10n::Mode::Clip);
	uint32_t stopped = r.stop;
	const bool drawn = f.rows.empty() || draw_pieces(r, 0, f.rows[0].end, stopped);
	if (!drawn || f.clipped) {
		const size_t next = f.rows.empty() ? 0 : f.rows[0].end;
		p = drawn && next < r.pieces.size() ? r.pieces[next].pos : stopped;
		return TEXT_FULL;
	}
	p = r.stop + 1;
	return TEXT_END;
}

// names worker: the decode hook for typed names (names.h).
bool Renderer::typed_name(uint32_t &p, TextStatus &st)
{
	std::u32string chars;
	uint32_t tail = 0, end = 0;
	if (!names::typed(m_bus, p, chars, tail, end))
		return false;
	l10n::RamMatch m;  // a translated RAM format (the deck label) goes first; its {part} is decoded
	uint32_t q = p;
	if (tail != end - 1 && from_ram(q, m))
		return false;
	Run r;
	r.pieces = typed_pieces(chars);
	r.stop = tail;
	const l10n::Fit f = l10n::fit(r.pieces, m_lang->fonts(), m_a.capacity - m_a.count, l10n::Mode::Clip);
	uint32_t stopped = r.stop;
	bool drawn = f.rows.empty() || draw_pieces(r, 0, f.rows[0].end, stopped);
	for (uint32_t q = tail; drawn && !f.clipped && m_bus.read8(q);) {  // ROM glyphs after the name
		if (full()) {
			drawn = false;
			break;
		}
		const uint8_t c = byte(q);
		put_glyph(glyph_of(c, q));
	}
	st = !drawn || f.clipped ? TEXT_FULL : TEXT_END;
	p = end;
	return true;
}

// A choice or menu item label from the pack: clipped to `limit` tiles; a label
// that does not fit is cut and the items after it are still drawn.
bool Renderer::label_pack(uint32_t &p, uint8_t limit)
{
	const Run r = decode(p, Ctx::Label, m_part);
	const l10n::Fit f = l10n::fit(r.pieces, m_lang->fonts(), limit, l10n::Mode::Clip);
	uint32_t stopped = r.stop;
	if (!f.rows.empty())
		draw_pieces(r, 0, f.rows[0].end, stopped);
	p = r.stop;
	return byte(p) == NEWLINE;
}

} // namespace

// l10n hook 4: a ROM string that has a translation is drawn from the overlay
// (string starts only; no-op without a language).
TextResult draw_text(Bus &bus, uint32_t src, TextArea &area)
{
	TextResult res;
	if (l10n::active() && names::draw_text_hook(bus, src, area, res))  // names worker: the pack's grid
		return res;
	return Renderer(bus, area).text(l10n::remap(src));
}
TextResult draw_plain(Bus &bus, uint32_t src, TextArea &area) { return Renderer(bus, area).plain(l10n::remap(src)); }
TextStatus draw_name(Bus &bus, uint32_t &src, TextArea &area)
{
	src = l10n::remap(src);
	return Renderer(bus, area).name(src);
}

} // namespace cf2::game::text
