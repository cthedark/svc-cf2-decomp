// SPDX-License-Identifier: MIT
// The tile text renderer (ROM 0x205FE2 and the routines it uses).
//
// Behaviour follows the ROM routine exactly, including its corner cases, since
// the rest of the game (cursor code, window code) relies on the variables and
// registers it leaves. Evidence: docs/notes-game.md.
#include "text_render.h"

#include "cards.h"
#include "l10n.h"

namespace cf2::game::text {

namespace {

// ROM data the prompt and choice codes use.
constexpr uint32_t kYesNoLabel = 0x206199;     // "     はい    いいえ" (glyph bytes, 0-terminated)
constexpr uint32_t kYesNoLabelAlt = 0x2061A7;  // the same, laid out for the second prompt layout
constexpr uint32_t kYesNoItems[2][2] = {       // [alt_prompt][layout == 2] item records for the cursor code
	{ 0x2061BE, 0x2061B2 },
	{ 0x2061D6, 0x2061CA },
};
constexpr uint32_t kChoice2Items = 0x206356, kChoice2ItemsLower = 0x206362, kChoice3Items = 0x20636E;
constexpr uint8_t kFirstMenuTile = 10;  // prompts, choices and menus draw from tile 10 of the window

// Per-character cost estimates (CPU states) on top of the glyph itself.
constexpr int kCharCost = 45, kInsertCost = 150, kMenuItemCost = 200;

class Renderer {
public:
	Renderer(Bus &bus, TextArea &area) : m_bus(bus), m_a(area), m_win(bus) {}

	TextResult text(uint32_t src);
	TextResult plain(uint32_t src);
	TextStatus name(uint32_t &src);

private:
	Bus &m_bus;
	TextArea &m_a;
	TextWindow m_win;

	uint8_t byte(uint32_t &p) { return m_bus.read8(p++); }
	bool full() const { return m_a.count >= m_a.capacity; }

	void put_glyph(uint16_t glyph)
	{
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
	TextResult choices(uint32_t p, uint8_t n);
	TextResult menu(uint32_t p);
};

TextResult Renderer::text(uint32_t p)
{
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
	// l10n hook 4: a translated label (two-byte glyphs; the ROM label has none,
	// so glyph_of draws it exactly as before)
	uint32_t q = l10n::remap(alt ? kYesNoLabelAlt : kYesNoLabel);
	for (;;) {
		const uint8_t c = byte(q);
		if (c == END)
			break;
		put_glyph(glyph_of(c, q));
		if (full())
			break;
	}
	return { p, TEXT_YES_NO, m_a.count, cursor ? uint8_t(YES_NO_DEFAULT_NO) : uint8_t(YES_NO) };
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
	uint32_t row_dest = tile_address(uint16_t(kFirstMenuTile + uint8_t(first_row + 2)));
	m_win.items = items;
	m_win.item_offset[0] = 0;
	m_win.item_offset[1] = 6;
	m_win.item_offset[2] = 12;
	// widths are reported, last choice first, to rows 0, 1, 2 (choice k -> index k + slot)
	const Ref<uint8_t> width_of[4] = { m_win.row2_width, m_win.row2_width, m_win.row1_width, m_win.row0_width };
	for (uint8_t k = n; k > 0; --k) {
		m_a.dest = row_dest;
		m_bus.charge(kMenuItemCost);
		if (!label(p, uint8_t(m_win.width - 2)))
			break;
		m_a.count = uint8_t(m_a.count + 2);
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
		if (!label(p, uint8_t(area - pos)))
			break;
		const uint8_t right = uint8_t(x + m_a.count);
		if (y <= 2 && row_width[y] < right)
			row_width[y] = right;
	}
	return { p, TEXT_CHOICES, m_win.width, MENU };
}

TextResult Renderer::plain(uint32_t p)
{
	for (;;) {
		const uint8_t c = byte(p);
		if (c == END)
			return { p, TEXT_END, m_a.count };
		put_glyph(glyph_of(c, p));
		if (full())
			return { p, m_bus.read8(p) == END ? TEXT_END : TEXT_FULL, m_a.count };
	}
}

} // namespace

// l10n hook 4: a ROM string that has a translation is drawn from the overlay
// (string starts only; no-op without a language).
TextResult draw_text(Bus &bus, uint32_t src, TextArea &area) { return Renderer(bus, area).text(l10n::remap(src)); }
TextResult draw_plain(Bus &bus, uint32_t src, TextArea &area) { return Renderer(bus, area).plain(l10n::remap(src)); }
TextStatus draw_name(Bus &bus, uint32_t &src, TextArea &area)
{
	src = l10n::remap(src);
	return Renderer(bus, area).name(src);
}

} // namespace cf2::game::text
