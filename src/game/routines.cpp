// SPDX-License-Identifier: MIT
// Register shims: each turns a ROM routine's register convention into a call
// of readable code (text.h, cards.h) and back. Registers a shim does not
// write keep their value, which is what the ROM routine does with every
// register it saves and restores. Evidence for each convention:
// docs/notes-game.md.
#include "routines.h"

#include "cards.h"
#include "text.h"
#include "text_render.h"

#include <bit>
#include <cstdlib>
#include <sstream>

namespace cf2::game {

namespace {

constexpr uint8_t kAllFlags = 0xff;

// Flag results of TLCS-900/H operations the shims have to reproduce because
// callers may read them.
bool even_parity16(uint16_t v) { return (std::popcount(v) & 1) == 0; }

// --- text ---------------------------------------------------------------------

// 0x2067FF: WA = text id -> XDE = string address. Nothing else changes but F.
void run_string_address(Regs &r, Bus &bus) { r.xde = text::string_address(bus, lo16(r.xwa)); }

// 0x2459CC: draw one glyph.
//   in:  BC = glyph number, W = paper colour, A = ink colour (2 bits each),
//        XIX = destination tile pattern.
//   out: XIX += 16; XIY = end of the glyph in the font; WA &= 0x0303. With the
//        font's own colours (paper 1, ink 3) the glyph is copied: BC = 0.
//        Otherwise it is recoloured: C = 0, B = colour of the last row's first
//        pixel << 6, DE = the last row written.
void run_draw_glyph(Regs &r, Bus &bus)
{
	const uint16_t wa = lo16(r.xwa) & 0x0303;
	const text::Colours colours{ byte1(wa), byte0(wa) };
	const uint16_t glyph = lo16(r.xbc);
	text::draw_glyph(bus, r.xix, glyph, colours);

	const uint16_t last_row = bus.read16(r.xix + 14);
	r.xiy = text::glyph_address(glyph) + 16;
	r.xix += 16;
	set_lo16(r.xwa, wa);
	if (colours.paper == 1 && colours.ink == 3) {
		set_lo16(r.xbc, 0);
		// `cp WA,0x0103` (equal), then the block copy clears H, V, N
		r.f = uint8_t((r.f & 0x28) | FLAG_Z);
	} else {
		set_lo16(r.xbc, uint16_t((((last_row >> 14) & 3) << 6) << 8));
		set_lo16(r.xde, last_row);
		// flags of the final `rlc 2,WA`
		r.f = uint8_t((r.f & 0x28) | ((wa & 0x8000) ? FLAG_S : 0) | (wa ? 0 : FLAG_Z) |
		              (even_parity16(wa) ? FLAG_V : 0) | (wa & 1 ? FLAG_C : 0));
	}
}

// 0x206882: take the next text argument.
//   out: carry set and XWA = the argument (zero-extended), or carry clear and
//        XWA unchanged when the list is empty.
void run_next_arg(Regs &r, Bus &bus)
{
	text::TextArgs args(bus);
	uint16_t value = 0;
	const bool ok = args.next(value);
	if (ok)
		r.xwa = value;
	r.set_carry(ok);
}

// The renderer's register convention: XIX = destination tile pattern (or BC =
// first tile number, for the entry points that compute it), H = column, L =
// count, QH = capacity, QL = row width, QW/QA = paper/ink colours.
text::TextArea area_from(const Regs &r)
{
	text::TextArea a;
	a.dest = r.xix;
	a.column = byte1(r.xhl);
	a.count = byte0(r.xhl);
	a.capacity = byte3(r.xhl);
	a.row_width = byte2(r.xhl);
	a.colours = { byte3(r.xwa), byte2(r.xwa) };
	return a;
}
uint32_t hl_from(const text::TextArea &a)
{
	return uint32_t(a.capacity) << 24 | uint32_t(a.row_width) << 16 | uint32_t(a.column) << 8 | a.count;
}
// Results: XDE = where the string goes on, W = width, A = status; H/L/QH/QL as
// the renderer left them. BC, XIX, XIY, XIZ are saved and restored by the ROM.
void set_text_result(Regs &r, const text::TextResult &res, const text::TextArea &a)
{
	r.xde = res.next;
	set_byte1(r.xwa, res.width);
	set_byte0(r.xwa, res.status);
	r.xhl = hl_from(a);
	// the prompt and choice code loads a ROM pointer into XBC and restores only BC
	if (res.code == text::YES_NO || res.code == text::YES_NO_DEFAULT_NO || res.code == text::CHOICE2 ||
	    res.code == text::CHOICE3)
		set_hi16(r.xbc, 0x0020);
}

// 0x205FE2: XDE = string, BC = first tile, H = capacity, L = row width.
void run_draw_text(Regs &r, Bus &bus)
{
	text::TextArea a = area_from(r);
	a.capacity = byte1(r.xhl);
	a.row_width = byte0(r.xhl);
	a.column = 0;
	a.count = 0;
	a.dest = text::tile_address(lo16(r.xbc));
	const text::TextResult res = text::draw_text(bus, r.xde, a);
	set_text_result(r, res, a);
}

// 0x205FDD: the same with WA = text id instead of XDE.
void run_draw_text_id(Regs &r, Bus &bus)
{
	r.xde = text::string_address(bus, lo16(r.xwa));
	run_draw_text(r, bus);
}

// 0x206425: as 0x205FE2, for strings without control codes.
void run_draw_plain(Regs &r, Bus &bus)
{
	text::TextArea a = area_from(r);
	a.capacity = byte1(r.xhl);
	a.row_width = byte0(r.xhl);
	a.column = 0;
	a.count = 0;
	a.dest = text::tile_address(lo16(r.xbc));
	const text::TextResult res = text::draw_plain(bus, r.xde, a);
	set_text_result(r, res, a);
}

// 0x206589: the name drawer the insert codes use, on the renderer's registers:
// XIZ = source (left after the last byte read), XIX/H/L advance, A = status.
// It also leaves the glyph routine's scratch values in W, BC, DE and XIY; its
// callers restore or overwrite them (docs/notes-game.md).
void run_draw_name(Regs &r, Bus &bus)
{
	text::TextArea a = area_from(r);
	uint32_t src = r.xiz;
	const text::TextStatus st = text::draw_name(bus, src, a);
	r.xiz = src;
	r.xix = a.dest;
	set_byte1(r.xhl, a.column);
	set_byte0(r.xhl, a.count);
	set_byte0(r.xwa, st);
}

// 0x206651 / 0x206686 / 0x2066B7 / 0x2066E1: draw a card name, a card's ability
// name, the player's or the opponent's name into the area that starts at tile
// BC, H tiles long. W = tiles drawn, A = status; all other registers are kept.
void draw_name_at(Regs &r, Bus &bus, uint32_t src)
{
	text::TextArea a = area_from(r);
	a.capacity = byte1(r.xhl);
	a.column = 0;
	a.count = 0;
	a.dest = text::tile_address(lo16(r.xbc));
	const text::TextStatus st = text::draw_name(bus, src, a);
	set_byte1(r.xwa, a.count);
	set_byte0(r.xwa, st);
}
void run_draw_card_name(Regs &r, Bus &bus)
{
	draw_name_at(r, bus, cards::record_address(bus, lo16(r.xwa)) + cards::NAME);
}
void run_draw_card_ability(Regs &r, Bus &bus)
{
	draw_name_at(r, bus, cards::record_address(bus, lo16(r.xwa)) + cards::ABILITY_NAME);
}
void run_draw_player_name(Regs &r, Bus &bus) { draw_name_at(r, bus, text::kPlayerName); }
void run_draw_opponent_name(Regs &r, Bus &bus) { draw_name_at(r, bus, text::kOpponentName); }

// --- cards --------------------------------------------------------------------

// 0x2518B1 and 0x24CD53: WA = card number -> XHL = address of its record.
void run_card_record(Regs &r, Bus &bus)
{
	r.xhl = cards::record_address(bus, lo16(r.xwa));
	set_lo16(r.xwa, uint16_t(lo16(r.xwa) << 2));  // the ROM multiplies WA by 4 in place
}

// 0x2183CD: WA = card number -> XHL = its record, card 1's record for an
// empty slot (0xFFFFFFFF in the table). WA is saved and restored.
void run_card_record_or_first(Regs &r, Bus &bus) { r.xhl = cards::record_address_or_first(bus, lo16(r.xwa)); }

// 0x211D6F: WA = card number -> B = rarity & 3. XWA = record address.
void run_card_rarity2(Regs &r, Bus &bus)
{
	const uint16_t card = lo16(r.xwa);
	r.xwa = cards::record_address(bus, card);
	set_byte1(r.xbc, uint8_t(cards::rarity(bus, card) & 3));
}

// 0x211D83: WA = card number -> B = rarity, at most 4. XWA = record address.
void run_card_rarity(Regs &r, Bus &bus)
{
	const uint16_t card = lo16(r.xwa);
	r.xwa = cards::record_address(bus, card);
	const uint8_t rarity = cards::rarity(bus, card);
	set_byte1(r.xbc, rarity <= 4 ? rarity : 4);
}

const std::vector<Routine> kTextRoutines = {
	{ 0x2067FF, "text.string_address", "text", run_string_address, { .f = kAllFlags },
	  "WA = text id -> XDE = string address (table 0x2E0000)" },
	{ 0x2459CC, "text.draw_glyph", "text", run_draw_glyph, {},
	  "draw glyph BC recoloured W/A into the tile pattern at XIX" },
	{ 0x206882, "text.next_arg", "text", run_next_arg, { .f = uint8_t(kAllFlags & ~FLAG_C) },
	  "next insert argument from the ring at 0x4140 -> WA, carry = got one" },
	{ 0x205FE2, "text.draw_text", "text", run_draw_text, { .f = kAllFlags },
	  "draw string XDE from tile BC (H tiles, rows of L) with all control codes" },
	{ 0x205FDD, "text.draw_text_id", "text", run_draw_text_id, { .f = kAllFlags },
	  "the same for text id WA" },
	{ 0x206425, "text.draw_plain", "text", run_draw_plain, { .f = kAllFlags },
	  "draw string XDE from tile BC (H tiles), no control codes" },
	{ 0x206589, "text.draw_name", "text", run_draw_name,
	  { .xwa = 0x0000FF00, .xbc = 0x0000FFFF, .xde = 0x0000FFFF, .xiy = 0xFFFFFFFF, .f = kAllFlags },
	  "draw name XIZ at the renderer's cursor (code 10 = player name)" },
	{ 0x206651, "text.draw_card_name", "text", run_draw_card_name, { .f = kAllFlags },
	  "draw the name of card WA from tile BC, H tiles" },
	{ 0x206686, "text.draw_card_ability", "text", run_draw_card_ability, { .f = kAllFlags },
	  "draw the ability name of card WA from tile BC, H tiles" },
	{ 0x2066B7, "text.draw_player_name", "text", run_draw_player_name, { .f = kAllFlags },
	  "draw the player's name (RAM 0x42C0) from tile BC, H tiles" },
	{ 0x2066E1, "text.draw_opponent_name", "text", run_draw_opponent_name, { .f = kAllFlags },
	  "draw the opponent's name (RAM 0x42C8) from tile BC, H tiles" },
	{ 0x2518B1, "card.record", "card", run_card_record, { .f = kAllFlags },
	  "WA = card number -> XHL = its 0x40-byte record (WA *= 4)" },
	{ 0x24CD53, "card.record_b", "card", run_card_record, { .f = kAllFlags },
	  "a second copy of card.record" },
	{ 0x2183CD, "card.record_or_first", "card", run_card_record_or_first, { .f = kAllFlags },
	  "WA = card number -> XHL = its record, card 1's for an empty slot" },
	{ 0x211D6F, "card.rarity2", "card", run_card_rarity2, { .f = kAllFlags },
	  "WA = card number -> B = rarity & 3, XWA = record" },
	{ 0x211D83, "card.rarity", "card", run_card_rarity, { .f = kAllFlags },
	  "WA = card number -> B = rarity (at most 4), XWA = record" },
};

std::vector<Routine> all_routines()
{
	std::vector<Routine> v = kTextRoutines;
	for (const auto *list : { &dialogue_routines(), &screen_routines(), &name_routines(), &cursor_routines() })
		v.insert(v.end(), list->begin(), list->end());
	return v;
}

} // namespace

// (built on first use: the parts live in other files, whose statics may not be
// initialised yet during static initialisation)
const std::vector<Routine> &routines()
{
	static const std::vector<Routine> v = all_routines();
	return v;
}

void call_routine(uint32_t addr, Regs &r, Bus &bus)
{
	const Routine *rt = find_routine(addr);
	if (rt)
		rt->run(r, bus);
	else
		bus.call_rom(addr, r);  // no readable version: the ROM routine
}

const Routine *find_routine(uint32_t addr)
{
	for (const Routine &r : routines())
		if (r.addr == addr)
			return &r;
	return nullptr;
}

bool select_routines(const std::string &list, std::vector<const Routine *> &out, std::string *err)
{
	out.clear();
	std::stringstream ss(list);
	std::string item;
	auto add = [&](const Routine *r) {
		for (const Routine *x : out)
			if (x == r)
				return;
		out.push_back(r);
	};
	while (std::getline(ss, item, ',')) {
		if (item.empty())
			continue;
		bool found = false;
		for (const Routine &r : routines()) {
			if (item == "all" || item == r.group || item == r.name) {
				add(&r);
				found = true;
			}
		}
		if (!found) {
			char *end = nullptr;
			const unsigned long a = std::strtoul(item.c_str(), &end, 16);
			if (end && *end == 0) {
				if (const Routine *r = find_routine(uint32_t(a))) {
					add(r);
					found = true;
				}
			}
		}
		if (!found) {
			if (err)
				*err = "unknown game routine '" + item + "' (use all, a group, a name or an address)";
			return false;
		}
	}
	return true;
}

} // namespace cf2::game
