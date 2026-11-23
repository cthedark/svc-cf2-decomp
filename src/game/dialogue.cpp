// SPDX-License-Identifier: MIT
// The dialogue box task (ROM 0x205596-0x205FD6) and its API (0x20680F-0x2068F4).
// Each step is the ROM code from one continuation address up to its RET; ROM
// addresses are given at each piece. Evidence: docs/notes-game.md (2026-11-22).
//
// Registers. ROM code that runs after a step reads registers the step left
// (the task list set-up stores a leftover XDE, a duel task reads a leftover
// XHL: notes-game.md, "Registers leak"), so the steps keep the CPU registers
// `r` exactly as the ROM leaves them, all but F. Every register write below
// that is not plain bookkeeping is one the ROM does: they are written where the
// ROM writes them, with the register part named (wa/a/w, bc/b/c, de/d/e, h/l),
// and the routines the ROM calls run through call_routine with the registers
// the ROM sets up, so their results carry on as well.
#include "dialogue.h"

#include "display.h"
#include "layout.h"
#include "routines.h"
#include "text.h"
#include "text_render.h"

#include <initializer_list>

namespace cf2::game::dialogue {

Vars::Vars(Bus &b)
    : timer(b, 0x410E), reveal_speed(b, 0x410F), text(b, 0x4110), mode(b, 0x4114), status(b, 0x4115),
      next_id(b, 0x4116), row_used{ { b, 0x4120 }, { b, 0x4121 }, { b, 0x4125 } }, reveal_cell(b, 0x4122),
      reveal_column(b, 0x4124), reveal_entry(b, 0x4126), reveal_flags(b, 0x4128), alt_prompt(b, 0x412A),
      speaker_line(b, 0x412B), speaker_box(b, 0x412C), speaker_face(b, 0x412E), speaker(b, 0x4132),
      speaker_shown(b, 0x4133), flags(b, 0x4150), answer(b, 0x4151), default_mode(b, 0x4152), style(b, 0x4153),
      window_kind(b, 0x4154), plane(b, 0x4155), frame_set(b, 0x4156), frame_set_shown(b, 0x4157), rows(b, 0x4158),
      text_x(b, 0x415A), text_y(b, 0x415B), row_width(b, 0x415C), text_tiles(b, 0x415D), colours(b, 0x415E),
      pos(b, 0x4160), size(b, 0x4162), palette(b, 0x4164), cursor(b, 0x416A), cursor_shown(b, 0x416B),
      menu_c(b, 0x416C), menu_flags(b, 0x416D), items(b, 0x4174), item_offset(b, 0x4178)
{
}

namespace {

constexpr uint32_t kVarsFirst = 0x4100, kVarsEnd = 0x4180;
constexpr uint32_t kDefaultModes = 0x205692;  // u8 per style
constexpr uint32_t kFrameSets = 0x2056BA;     // u16 first glyph per frame set
constexpr uint32_t kFontDescriptor = 0x28D000;
constexpr uint32_t kBackdropRect = 0x5AB8, kBackdropOn = 0x5AEF;  // (guess: a raster effect behind the window)
constexpr uint32_t kPaletteSet = 0x4187;
constexpr uint32_t kItemOffsets = 0x4178;

// ROM routines the box calls (readable versions where they exist).
enum RomRoutine : uint32_t {
	NEXT_ARG = 0x206882,
	STRING_ADDRESS = 0x2067FF,
	DRAW_TEXT = 0x205FE2,
	DRAW_NAME = 0x206589,
	DRAW_GLYPH = 0x2459CC,
	FILL = 0x2009DB,
	FILL_RUN = 0x200A31,
};

// Tiles of the window (character RAM tile numbers).
enum Tile : uint16_t {
	TILE_ARROW = 4,         // "more text" arrow
	TILE_CURSOR = 5,
	TILE_NAME_BORDER = 6,   // frame pieces 6-8 (6 corner, 7 edge)
	TILE_EDGE = 7,
	TILE_BLANK = 9,         // an opaque blank (glyph 0x40)
	TILE_TEXT = 10,         // first tile of the text rows
	TILE_NAME = 0x40,       // speaker name label, 8 shown (up to 16 drawn)
	FLIP_V = 0x4000,        // map entry bit 14
};
// Sound numbers (A = number, W = kind; see rom::Calls::sound).
enum Sound : uint16_t {
	SND_OPEN = 0x8085,
	SND_PAGE = 0x4009,
	SND_CURSOR = 0x4005,
	SND_CONFIRM = 0x4000,
	SND_CANCEL = 0x4006,
	SND_ANSWER = 0x6005,
};
constexpr uint8_t kMusicDialogue = 2;  // (guess)
constexpr uint8_t kFastForwardFrames = 7, kAnswerFrames = 0x10, kNoSpeakerName = 0x80;
constexpr uint32_t kSpeakerNames = text::kIdsSpeaker;

// Cost estimates (CPU states) per piece of work, on top of what the callees charge.
constexpr int kStepCost = 25, kPageCost = 850, kTileCopyCost = 60, kInputCost = 420, kRevealCost = 120,
              kBlinkCost = 130;

using text::TextStatus;

uint8_t lo(uint16_t v) { return uint8_t(v); }
uint8_t hi(uint16_t v) { return uint8_t(v >> 8); }

// Register part writers, named as in TLCS-900/H assembly.
void wa(Regs &r, uint16_t v) { set_lo16(r.xwa, v); }
void a(Regs &r, uint8_t v) { set_byte0(r.xwa, v); }
void w(Regs &r, uint8_t v) { set_byte1(r.xwa, v); }
void bc(Regs &r, uint16_t v) { set_lo16(r.xbc, v); }
void b(Regs &r, uint8_t v) { set_byte1(r.xbc, v); }
void c(Regs &r, uint8_t v) { set_byte0(r.xbc, v); }
void de(Regs &r, uint16_t v) { set_lo16(r.xde, v); }
void d(Regs &r, uint8_t v) { set_byte1(r.xde, v); }
void e(Regs &r, uint8_t v) { set_byte0(r.xde, v); }
void h(Regs &r, uint8_t v) { set_byte1(r.xhl, v); }
void l(Regs &r, uint8_t v) { set_byte0(r.xhl, v); }
uint8_t A(const Regs &r) { return byte0(r.xwa); }
uint8_t W(const Regs &r) { return byte1(r.xwa); }
uint8_t B(const Regs &r) { return byte1(r.xbc); }
uint8_t C(const Regs &r) { return byte0(r.xbc); }
uint8_t D(const Regs &r) { return byte1(r.xde); }
uint8_t E(const Regs &r) { return byte0(r.xde); }
uint8_t H(const Regs &r) { return byte1(r.xhl); }

// 0x205696: XBC = the first glyph of frame set A (low nibble) as a 0x2056BA
// table entry read into BC; A = the table offset.
void frame_glyph(Bus &bus, Regs &r)
{
	r.xbc = 0x00200000u | (kFrameSets & 0xFFFF);
	a(r, uint8_t((A(r) & 0x0F) * 2));
	bc(r, bus.read16(kFrameSets + A(r)));
}

// 0x205554: a glyph's address through the font descriptor at 0x28D000.
uint32_t font_glyph(Bus &bus, uint16_t glyph)
{
	const uint32_t desc = bus.read32(kFontDescriptor);
	return bus.read32(desc + 2) + uint16_t(glyph << 4);
}

// 0x2067D5: copies glyph WA unchanged into H tiles from tile BC (H = 0: 256).
// Leaves H = 0, every other register as it was.
void fill_tiles(Bus &bus, Regs &r)
{
	const uint32_t src = font_glyph(bus, lo16(r.xwa));
	uint32_t dest = uint16_t(0xA000 + uint16_t(lo16(r.xbc) << 4));
	unsigned n = H(r) ? H(r) : 256;
	do {
		for (uint32_t i = 0; i < 16; ++i)
			bus.write8(dest + i, bus.read8(src + i));
		dest += 16;
		bus.charge(kTileCopyCost);
	} while (--n);
	h(r, 0);
}

// 0x2459CC with the font's colours, for the window's own glyphs.
void glyph(Bus &bus, Regs &r) { call_routine(DRAW_GLYPH, r, bus); }

// The x of an item of the built-in prompt records (yes/no in both layouts and
// window heights, 2/3-choice lists) comes from the layout table; a menu
// record's own x (`rom_x`, in the text) is used as it is.
uint8_t prompt_x(uint32_t record, uint8_t rom_x)
{
	if (!layout::active())
		return rom_x;
	struct Rec {
		uint32_t addr;
		layout::Id x;
	};
	static constexpr Rec kRecords[] = {
		{ 0x2061B2, layout::YES_X }, { 0x2061B8, layout::NO_X },          // yes/no, 2-row window
		{ 0x2061BE, layout::YES_X }, { 0x2061C4, layout::NO_X },          // yes/no, 3-row window
		{ 0x2061CA, layout::ALT_YES_X }, { 0x2061D0, layout::ALT_NO_X },  // second layout
		{ 0x2061D6, layout::ALT_YES_X }, { 0x2061DC, layout::ALT_NO_X },
		{ 0x206356, layout::CHOICE_X }, { 0x20635C, layout::CHOICE_X },   // 2 choices
		{ 0x206362, layout::CHOICE_X }, { 0x206368, layout::CHOICE_X },   // 2 choices, one row lower
		{ 0x20636E, layout::CHOICE_X }, { 0x206374, layout::CHOICE_X }, { 0x20637A, layout::CHOICE_X },
	};
	for (const Rec &x : kRecords)
		if (x.addr == (record & 0xFFFFFF))
			return uint8_t(layout::get(x.x));
	return rom_x;
}

class Box {
public:
	Box(Bus &bus, rom::Calls &rom, Regs &regs, uint32_t slot)
	    : m_bus(bus), m_rom(rom), r(regs), v(bus), m_slot(bus, slot)
	{
	}

	void run(uint32_t step);

private:
	Bus &m_bus;
	rom::Calls &m_rom;
	Regs &r;
	Vars v;
	task::Slot m_slot;

	// `lda XIX,step; ld (XIZ),XIX`
	void resume_at(Step s)
	{
		r.xix = s;
		m_slot.resume_at(s);
	}
	uint8_t map_flags() const { return uint8_t(v.plane | display::SCROLLED); }
	uint8_t palette_bits() const { return uint8_t(v.palette << 1); }
	// A map entry in the window's palette.
	uint16_t entry(uint16_t tile) const { return uint16_t((uint16_t(palette_bits()) << 8) + tile); }
	uint8_t pressed() const { return m_bus.read8(kPadPressed) & (kButtonA | kButtonB); }
	bool b_held() const { return (m_bus.read8(kPadHeld) & kButtonB) != 0; }
	// The text area's first cell: window position + text offset (8-bit adds).
	uint16_t text_cell() const
	{
		return uint16_t(uint8_t(lo(v.pos) + v.text_x) | uint8_t(hi(v.pos) + v.text_y) << 8);
	}

	// ROM routines, on the live registers
	bool next_arg()
	{
		call_routine(NEXT_ARG, r, m_bus);
		return r.carry();
	}
	void string_address() { call_routine(STRING_ADDRESS, r, m_bus); }
	void fill() { call_routine(FILL, r, m_bus); }
	void fill_run() { call_routine(FILL_RUN, r, m_bus); }

	void start();
	void idle();
	void wait_open();
	void opened();
	void begin_text();
	void new_page();
	void page();
	TextStatus draw_row();
	void speaker_label();
	void reveal_row0();
	void reveal_row1();
	void reveal_row2();
	void next_row(uint8_t row);
	void reveal_tile();
	void reveal_all();
	void after_page();
	void wait_key_only();
	void wait_key();
	void fast_delay();
	void next_page();
	void end_of_text();
	void end_blink();
	void end_wait();
	void close_window();
	void wait_close();
	void done();
	void prompt();
	void prompt_input();
	void move_cursor();
	void cursor_moved();
	void cursor_blink();
	void draw_cursor_at(uint8_t item, uint8_t tile);
	void erase_cursor();
	void confirm();
	void cancel_no();
	void cancel_menu();
	void cancel_menu_step();
	void answered();
	void answer_delay();
	void after_answer();
	void blink_arrow();
	void draw_arrow(uint16_t tile);
	void scan_speaker();
	void set_backdrop();
};

void Box::run(uint32_t step)
{
	m_bus.charge(kStepCost);
	switch (Step(step)) {
	case START: return start();
	case IDLE: return idle();
	case WAIT_OPEN: return wait_open();
	case PAGE: return page();
	case REVEAL_ROW0: return reveal_row0();
	case REVEAL_ROW1: return reveal_row1();
	case REVEAL_ROW2: return reveal_row2();
	case WAIT_KEY_ONLY: return wait_key_only();
	case WAIT_KEY: return wait_key();
	case FAST_DELAY: return fast_delay();
	case NEXT_PAGE: return next_page();
	case END_BLINK: return end_blink();
	case END_WAIT: return end_wait();
	case CLOSE: return close_window();
	case CLOSE_ERASED: return done();
	case WAIT_CLOSE: return wait_close();
	case PROMPT_INPUT: return prompt_input();
	case CANCEL_MENU: return cancel_menu_step();
	case ANSWER_DELAY: return answer_delay();
	case AFTER_ANSWER: return after_answer();
	}
}

// 0x205728
void Box::start()
{
	m_rom.music(kMusicDialogue);
	m_rom.sound(SND_OPEN);
	resume_at(IDLE);
}

// 0x20573D: take the next text id and open the window for it.
void Box::idle()
{
	if (!next_arg())
		return;
	const uint16_t id = lo16(r.xwa);
	v.flags = uint8_t(v.flags | BOX_OPEN);
	v.next_id = id;
	de(r, 0xFFFF);
	bc(r, 0);
	v.alt_prompt = 0;
	v.speaker_box = 0;
	v.speaker_face = 0xFFFF;
	v.speaker_line = 0;
	v.speaker = 0xFF;
	v.speaker_shown = 0xFF;
	string_address();
	if (m_bus.read8(r.xde) == text::SPEAKER)
		v.speaker_line = 0xFF;
	a(r, v.mode & OPEN_MASK);
	switch (A(r)) {
	case 1:  // 0x2057E2: no frame, only clear the text area
		de(r, entry(TILE_BLANK));
		wa(r, text_cell());
		c(r, v.row_width);
		b(r, uint8_t(v.rows * 2 - 1));
		h(r, map_flags());
		fill();
		return begin_text();
	case 3:  // 0x2057A9: the open animation; wait for it
		m_rom.window_animation(v.pos, v.size, 0, palette_bits(), v.timer.addr());
		resume_at(WAIT_OPEN);
		return wait_open();
	default:  // 0x205780: the frame at once
		m_rom.window_frame(v.pos, v.size, entry(0), map_flags());
		set_backdrop();
		return opened();
	}
}

// 0x2057C8: the animation task writes 0xFF when the window is open.
void Box::wait_open()
{
	if (v.timer != 0xFF)
		return;
	opened();
}

// 0x2057CF: the "window opens" sound plays only for texts in the default mode.
void Box::opened()
{
	a(r, v.default_mode);
	if (v.mode == A(r))
		m_rom.sound(SND_PAGE);
	begin_text();
}

// 0x20580F: start the text `next_id`.
void Box::begin_text()
{
	wa(r, v.next_id);
	string_address();
	v.text = r.xde;
	v.next_id = 0xFFFF;
	v.status = 0;
	new_page();
}

// 0x205825: blank the text tiles; a new speaker gets the name label's border.
void Box::new_page()
{
	r.xde = v.text;
	scan_speaker();
	wa(r, 0x40);  // glyph 0x40, an opaque blank
	de(r, TILE_EDGE);
	h(r, v.text_tiles);
	bc(r, TILE_TEXT);
	fill_tiles(m_bus, r);
	wa(r, uint16_t(v.speaker | v.speaker_shown << 8));
	if (W(r) != A(r)) {
		// the label's top edge (7 cells from x + 1), then its corner (`dec DE`: tile 6)
		d(r, uint8_t(D(r) + palette_bits()));
		wa(r, v.pos);
		a(r, uint8_t(A(r) + 1));
		bc(r, 0x0107);
		h(r, map_flags());
		fill();
		de(r, uint16_t(lo16(r.xde) - 1));
		wa(r, v.pos);
		bc(r, 0x0101);
		fill();
	}
	resume_at(PAGE);
}

// 0x205FB3: the speaker of the page: an `08 xx` before the first glyph. Reads
// from XDE on; C = the last byte read. (Code 17 skips the byte after it here,
// though it takes no byte in the text.)
void Box::scan_speaker()
{
	for (;;) {
		c(r, m_bus.read8(r.xde++));
		if (C(r) >= text::FIRST_GLYPH || C(r) <= text::PAGE_LAST)
			return;  // a glyph or the end of the string
		if (C(r) == text::SPEAKER) {
			c(r, m_bus.read8(r.xde++));
			v.speaker = C(r);
		} else if (C(r) == 0x17) {
			c(r, m_bus.read8(r.xde++));
		}
	}
}

// 0x206ABC (WA = position, BC = size): when the backdrop effect is on, it
// covers the window rectangle.
void Box::set_backdrop()
{
	wa(r, v.pos);
	bc(r, v.size);
	if (m_bus.read8(kBackdropOn) == 0)
		return;
	c(r, uint8_t(C(r) + A(r) - 1));  // right column
	b(r, uint8_t(B(r) + W(r) - 1));  // bottom row
	if (A(r) == C(r) || B(r) == W(r))
		return;
	set_hi16(r.xwa, lo16(r.xbc));
	m_bus.write32(kBackdropRect, r.xwa);
}

// One renderer call (0x205FE2) for a row of the page: XDE = text, BC = first
// tile, H = L = row width, QW/QA = colours.
TextStatus Box::draw_row()
{
	call_routine(DRAW_TEXT, r, m_bus);
	return TextStatus(A(r));
}

// 0x205875: draw the page: up to `rows` rows of text, one renderer call per row
// (each row is its own text area of `row_width` tiles). Each row records the
// tiles it used; a yes/no prompt reports its label width for the row it sits in.
void Box::page()
{
	m_bus.charge(kPageCost);
	a(r, 0);
	for (auto &u : v.row_used)
		u = 0;
	r.xde = v.text;
	wa(r, v.colours);
	set_hi16(r.xwa, v.colours);
	bc(r, TILE_TEXT);
	l(r, v.row_width);
	h(r, v.row_width);
	TextStatus st = draw_row();
	if (st != text::TEXT_CHOICES) {
		v.row_used[0] = W(r);
		if (st == text::TEXT_YES_NO) {
			v.row_used[1] = W(r);
			if (v.rows != 2) {
				v.row_used[1] = 0;
				v.row_used[2] = W(r);
			}
		} else if (st != text::TEXT_END) {
			l(r, v.row_width);
			h(r, v.row_width);
			bc(r, uint16_t(v.row_width + TILE_TEXT));
			st = draw_row();
			if (st != text::TEXT_CHOICES) {
				v.row_used[1] = W(r);
				if (v.rows != 2 && st != text::TEXT_END) {
					if (st == text::TEXT_YES_NO) {
						v.row_used[1] = 0;
						v.row_used[2] = W(r);
					} else {
						l(r, v.row_width);
						h(r, v.row_width);
						bc(r, uint16_t(uint8_t(v.row_width * 2) + TILE_TEXT));
						draw_row();
						v.row_used[2] = W(r);
					}
				}
			}
		}
	}
	v.status = A(r);
	v.text = r.xde;

	// 0x205912: a new speaker's name label
	wa(r, uint16_t(v.speaker | v.speaker_shown << 8));
	if (W(r) != A(r)) {
		v.speaker_shown = A(r);
		speaker_label();
		de(r, TILE_NAME);
		d(r, uint8_t(D(r) + palette_bits()));
		wa(r, v.pos);
		bc(r, 0x0108);
		h(r, map_flags());
		fill_run();
	}

	// 0x20593F: the reveal starts at row 0's first cell
	wa(r, text_cell() & 0x1F1F);
	v.reveal_cell = lo16(r.xwa);
	de(r, entry(TILE_TEXT));
	v.reveal_entry = lo16(r.xde);
	v.reveal_column = 0;
	h(r, map_flags());
	v.reveal_flags = H(r);
	a(r, v.mode & REVEAL_MASK);
	if (A(r) == 0x10 || v.status == text::TEXT_CHOICES)
		return reveal_all();
	w(r, A(r) == 0x20 ? 1 : 4);
	a(r, 1);
	v.timer = A(r);
	v.reveal_speed = W(r);
	resume_at(REVEAL_ROW0);
	reveal_row0();
}

// 0x206512: the speaker name label in tiles 0x40-0x4F: the frame's left cap,
// the name (string 3000 + speaker), the right cap. XHL and XDE are saved.
void Box::speaker_label()
{
	const uint32_t saved_hl = r.xhl, saved_de = r.xde;
	a(r, v.frame_set);
	frame_glyph(m_bus, r);
	const uint16_t base = lo16(r.xbc);
	wa(r, base);
	bc(r, TILE_NAME);
	h(r, 1);
	fill_tiles(m_bus, r);
	wa(r, uint16_t(base + 1));
	bc(r, TILE_NAME + 1);
	h(r, 7);
	fill_tiles(m_bus, r);
	wa(r, 0);
	a(r, v.speaker);
	if (A(r) != kNoSpeakerName) {
		wa(r, uint16_t(lo16(r.xwa) + kSpeakerNames));
		string_address();
		a(r, v.frame_set);
		frame_glyph(m_bus, r);
		const uint32_t saved_iz = r.xiz;
		const uint16_t saved_bc = lo16(r.xbc);
		r.xiz = r.xde;  // the name
		wa(r, v.colours);
		set_hi16(r.xwa, v.colours);
		r.xix = text::tile_address(TILE_NAME);
		bc(r, uint16_t(saved_bc + 3));
		glyph(m_bus, r);
		r.xhl = 0x0E000000;  // capacity 14, row width 0, column 0, count 0
		call_routine(DRAW_NAME, r, m_bus);
		bc(r, saved_bc);
		r.xiz = saved_iz;
		wa(r, hi16(r.xwa));
		bc(r, uint16_t(saved_bc + 4));
		glyph(m_bus, r);
	}
	r.xde = saved_de;
	r.xhl = saved_hl;
}

// 0x20599F / 0x2059E0 / 0x205A2D: reveal row 0 / 1 / 2 tile by tile while
// the row has tiles left (0x205EE8); then set up the next row or finish.
void Box::reveal_row0()
{
	m_bus.charge(kRevealCost);
	c(r, v.reveal_column);
	if (v.row_used[0] > C(r))
		return reveal_tile();
	next_row(1);
	resume_at(REVEAL_ROW1);
	reveal_row1();
}

void Box::reveal_row1()
{
	m_bus.charge(kRevealCost);
	c(r, v.reveal_column);
	if (v.row_used[1] > C(r))
		return reveal_tile();
	if (v.rows == 2)
		return after_page();
	next_row(2);
	resume_at(REVEAL_ROW2);
	reveal_row2();
}

void Box::reveal_row2()
{
	m_bus.charge(kRevealCost);
	c(r, v.reveal_column);
	if (v.row_used[2] > C(r))
		return reveal_tile();
	after_page();
}

// 0x2059AA / 0x2059F3: the reveal moves to text row `row` (2 map rows apart);
// its first map entry is in BC.
void Box::next_row(uint8_t row)
{
	wa(r, text_cell());
	w(r, uint8_t(W(r) + 2 * row));
	wa(r, lo16(r.xwa) & 0x1F1F);
	v.reveal_cell = lo16(r.xwa);
	d(r, palette_bits());
	bc(r, TILE_TEXT);
	for (uint8_t i = 0; i < row; ++i)
		c(r, uint8_t(C(r) + v.row_width));
	b(r, uint8_t(B(r) + D(r)));
	v.reveal_entry = lo16(r.xbc);
	v.reveal_column = 0;
}

// 0x205EE8: every `reveal_speed` frames, one more tile on the map.
void Box::reveal_tile()
{
	v.timer = uint8_t(v.timer - 1);
	if (v.timer != 0)
		return;
	v.timer = v.reveal_speed;
	wa(r, v.reveal_cell);
	bc(r, 0x0101);
	de(r, v.reveal_entry);
	h(r, v.reveal_flags);
	fill_run();
	v.reveal_cell = uint16_t((v.reveal_cell & 0xFF00) | uint8_t(v.reveal_cell + 1));
	v.reveal_column = uint8_t(v.reveal_column + 1);
	v.reveal_entry = uint16_t(v.reveal_entry + 1);
}

// 0x205A3A: the whole page at once, row by row (rows are 2 map rows apart).
void Box::reveal_all()
{
	const uint8_t rows = v.rows == 2 ? 2 : 3;
	for (uint8_t row = 0; row < rows; ++row) {
		b(r, 1);
		c(r, v.row_width);
		wa(r, v.reveal_cell);
		de(r, v.reveal_entry);
		h(r, v.reveal_flags);
		w(r, uint8_t(W(r) + 2 * row));
		for (uint8_t i = 0; i < row; ++i)
			e(r, uint8_t(E(r) + C(r)));
		fill_run();
	}
	after_page();
}

// 0x205A8D: the page is up. Prompts go to the cursor steps; otherwise wait for
// a button, taking the next id first if the text ended.
void Box::after_page()
{
	a(r, v.status);
	if (A(r) == text::TEXT_YES_NO || A(r) == text::TEXT_CHOICES)
		return prompt();
	v.flags = uint8_t(v.flags | PAGE_WAIT);
	if (v.status == text::TEXT_END) {
		if (!next_arg())
			return end_of_text();
		v.next_id = lo16(r.xwa);
	}
	v.timer = 0;
	a(r, v.mode & WAIT_MASK);
	resume_at(WAIT_KEY_ONLY);
	if (A(r) == 0x80)
		return;
	resume_at(WAIT_KEY);
}

// 0x205AD1
void Box::wait_key_only()
{
	a(r, pressed());
	if (A(r))
		next_page();
}

// 0x205ADC: wait for A/B with the arrow blinking; holding B fast-forwards
// after 7 frames (not in the instant reveal mode).
void Box::wait_key()
{
	a(r, pressed());
	if (A(r))
		return next_page();
	a(r, v.mode & REVEAL_MASK);
	if (A(r) == 0x10 || !b_held())
		return blink_arrow();
	m_slot.timer = kFastForwardFrames;
	resume_at(FAST_DELAY);
	fast_delay();
}

// 0x205B04
void Box::fast_delay()
{
	m_slot.timer = uint8_t(m_slot.timer - 1);
	if (m_slot.timer == 0)
		next_page();
}

// 0x205B09: clear the text rows on the map and the arrow, then the next page
// of this text, or the next text.
void Box::next_page()
{
	m_rom.sound(SND_PAGE);
	de(r, v.colours == 0x0103 ? TILE_BLANK : 0);
	b(r, palette_bits());
	d(r, uint8_t(D(r) + B(r)));
	wa(r, text_cell() & 0x1F1F);
	b(r, uint8_t(v.rows * 2 - 1));
	c(r, v.row_width);
	h(r, v.reveal_flags);
	fill();
	draw_arrow(FLIP_V | TILE_EDGE);  // (inline in the ROM, 0x205B4A)
	v.flags = uint8_t(v.flags & ~PAGE_WAIT);
	if (v.next_id == 0xFFFF)
		new_page();
	else
		begin_text();
}

// 0x205B90: no text left.
void Box::end_of_text()
{
	a(r, v.mode);
	w(r, v.mode);
	v.timer = 0;
	resume_at(END_BLINK);
	a(r, A(r) & WAIT_MASK);
	if (A(r) == 0x40)
		return;
	w(r, W(r) & CLOSE_MASK);
	if (W(r) == 4)
		return done();
	resume_at(END_WAIT);
}

// 0x205BBA
void Box::end_blink()
{
	a(r, pressed());
	if (!A(r))
		return blink_arrow();
	draw_arrow(FLIP_V | TILE_EDGE);
	m_rom.sound(SND_PAGE);
	close_window();
}

// 0x205BC9
void Box::end_wait()
{
	a(r, pressed());
	if (!A(r))
		return;
	m_rom.sound(SND_PAGE);
	close_window();
}

// 0x205BD9: close as the mode says.
void Box::close_window()
{
	a(r, v.mode & CLOSE_MASK);
	switch (A(r)) {
	case 4:
		return done();
	case 0x0C:  // 0x205C15
		m_rom.window_animation(v.pos, v.size, 1, palette_bits(), v.timer.addr());
		resume_at(WAIT_CLOSE);
		return wait_close();
	default:
		m_rom.erase_window(v.pos, v.size, map_flags());
		r.xwa = 0xFFFFFFFF;
		m_bus.write32(kBackdropRect, r.xwa);
		m_bus.write8(kBackdropOn, uint8_t(m_bus.read8(kBackdropOn) & ~1));
		resume_at(CLOSE_ERASED);
		return;
	}
}

// 0x205C34
void Box::wait_close()
{
	if (v.timer == 0xFF)
		done();
}

// 0x205C3B: back to waiting for a text id.
void Box::done()
{
	a(r, 0);
	v.alt_prompt = 0;
	v.speaker_line = 0;
	w(r, v.flags & 0x1F);
	v.flags = W(r);
	resume_at(IDLE);
}

// 0x205C58: a yes/no prompt, a choice list or a menu was drawn.
void Box::prompt()
{
	v.flags = uint8_t(v.flags | PROMPT_UP);
	v.cursor_shown = v.cursor;
	v.timer = 0;
	resume_at(PROMPT_INPUT);
	cursor_blink();
}

// 0x205C72: A answers, B depends on the menu's c byte, the pad moves the cursor.
void Box::prompt_input()
{
	m_bus.charge(kInputCost);
	v.flags = uint8_t(v.flags & ~FAST_HELD);
	if (v.menu_flags & 0x80)
		return cursor_moved();  // the caller set the cursor (0x2068D0)
	w(r, v.menu_c);
	a(r, m_bus.read8(kPadPressed));
	if (A(r) & kButtonA)
		return confirm();
	if (A(r) & kButtonB) {
		if (W(r) == 0)
			return move_cursor();
		if (W(r) == 1)
			return cancel_no();
		if (W(r) >= 0x10)
			return cancel_menu();
	}
	if (W(r) == 2 && b_held()) {
		v.flags = uint8_t(v.flags | FAST_HELD);
		return cursor_blink();
	}
	move_cursor();
}

// 0x205CAE: the item record's movement bytes (up, down, left, right) give the
// item each direction leads to; the lowest pressed direction counts.
void Box::move_cursor()
{
	h(r, m_bus.read8(kPadRepeat) & 0x0F);
	if (!H(r))
		return cursor_blink();
	// XIX = the cursor item's record + 2 (its movement bytes)
	a(r, v.cursor);
	w(r, 0);
	a(r, m_bus.read8(kItemOffsets + int8_t(A(r))));
	r.xix = v.items + int16_t(lo16(r.xwa)) + 2;
	a(r, 0);
	while (!((H(r) >> (A(r) & 7)) & 1))
		a(r, uint8_t(A(r) + 1));
	a(r, m_bus.read8(r.xix + int8_t(A(r))));
	if (v.cursor == A(r))
		return cursor_blink();
	v.cursor = A(r);
	cursor_moved();
}

// 0x205CEA
void Box::cursor_moved()
{
	a(r, v.cursor);
	if (v.cursor_shown != A(r)) {
		v.timer = 0;
		m_rom.sound(SND_CURSOR);
	}
	cursor_blink();
}

// 0x205D00: move the cursor tile to the current item, blinking (16 frames on,
// 16 off).
void Box::cursor_blink()
{
	erase_cursor();
	v.menu_flags = uint8_t(v.menu_flags & 0x7F);
	a(r, uint8_t((v.timer + 1) & 0x1F));
	v.timer = A(r);
	if (A(r) & 0x10)
		return;
	draw_cursor_at(v.cursor, TILE_CURSOR);
}

// 0x205D1A / 0x205E94: tile `tile` at the cursor cell of item `item`: one cell
// left of its label (x - 1), its row 2 map rows apart (2y), from the text area.
void Box::draw_cursor_at(uint8_t item, uint8_t tile)
{
	a(r, item);
	w(r, 0);
	a(r, m_bus.read8(kItemOffsets + int8_t(A(r))));
	r.xix = v.items + int16_t(lo16(r.xwa));
	wa(r, v.pos);
	w(r, uint8_t(W(r) + v.text_y));
	a(r, uint8_t(A(r) + v.text_x));
	c(r, m_bus.read8(r.xix + 1));  // item y
	c(r, uint8_t(C(r) * 2));
	w(r, uint8_t(W(r) + C(r)));
	c(r, prompt_x(r.xix, m_bus.read8(r.xix)));  // item x
	c(r, uint8_t(C(r) - 1));
	a(r, uint8_t(A(r) + C(r)));
	wa(r, lo16(r.xwa) & 0x1F1F);
	bc(r, 0x0101);
	h(r, map_flags());
	de(r, tile);
	d(r, palette_bits());
	fill();
}

// 0x205E94
void Box::erase_cursor()
{
	draw_cursor_at(v.cursor_shown, TILE_BLANK);
	v.cursor_shown = v.cursor;
}

// 0x205D66: A. Choices and menus answer 1 (the caller reads the cursor);
// a yes/no prompt answers the item + 1.
void Box::confirm()
{
	v.timer = 0;
	cursor_blink();
	a(r, v.menu_flags & 0x0F);
	const bool choices = A(r) == 1;
	m_rom.sound(SND_ANSWER);
	if (choices) {
		m_rom.sound(SND_CONFIRM);
		v.answer = 1;
	} else {
		m_rom.sound(v.cursor == 0 ? SND_CONFIRM : SND_CANCEL);
		a(r, uint8_t(v.cursor + 1));
		v.answer = A(r);
	}
	answered();
}

// 0x205DB2: B on a yes/no prompt answers "no" (a choice list keeps its cursor).
void Box::cancel_no()
{
	v.timer = 0;
	cursor_blink();
	m_rom.sound(SND_ANSWER);
	m_rom.sound(SND_CANCEL);
	a(r, v.menu_flags & 0x0F);
	if (A(r) != 1)
		v.cursor = 1;
	v.answer = 2;
	answered();
}

// 0x205DDF: B on a menu with c >= 0x10 chooses item c - 0x10, next tick.
void Box::cancel_menu()
{
	v.timer = 0;
	cursor_blink();
	m_rom.sound(SND_ANSWER);
	m_rom.sound(SND_CANCEL);
	resume_at(CANCEL_MENU);
}

// 0x205DFD
void Box::cancel_menu_step()
{
	a(r, uint8_t(v.menu_c - 0x10));
	v.cursor = A(r);
	v.answer = 1;
	answered();
}

// 0x205E0D
void Box::answered()
{
	v.flags = uint8_t(v.flags & ~PROMPT_UP);
	m_slot.timer = kAnswerFrames;
	resume_at(ANSWER_DELAY);
	answer_delay();
}

// 0x205E1D: after the delay the cursor goes (unless the window stays).
void Box::answer_delay()
{
	m_slot.timer = uint8_t(m_slot.timer - 1);
	if (m_slot.timer != 0)
		return;
	a(r, v.mode & CLOSE_MASK);
	if (A(r) == 4)
		return after_answer();
	erase_cursor();
	resume_at(AFTER_ANSWER);
}

// 0x205E38: a text id queued after the prompt is shown next; else close.
void Box::after_answer()
{
	if (!next_arg())
		return close_window();
	v.next_id = lo16(r.xwa);
	resume_at(NEXT_PAGE);
}

// 0x205E4A: the "more" arrow blinks, 16 frames each way.
void Box::blink_arrow()
{
	m_bus.charge(kBlinkCost);
	a(r, uint8_t((v.timer + 1) & 0x1F));
	v.timer = A(r);
	draw_arrow((A(r) & 0x10) ? uint16_t(FLIP_V | TILE_EDGE) : uint16_t(TILE_ARROW));
}

// 0x205E5E / 0x205E61 (WA = tile): the arrow cell is in the window's bottom
// edge, column 17.
void Box::draw_arrow(uint16_t tile)
{
	wa(r, tile);
	de(r, 0);
	d(r, palette_bits());
	de(r, uint16_t(lo16(r.xde) + lo16(r.xwa)));
	wa(r, v.pos);
	c(r, uint8_t(v.rows * 2));
	w(r, uint8_t(W(r) + C(r) + v.text_y - 1));
	a(r, uint8_t(A(r) + 0x11));
	wa(r, lo16(r.xwa) & 0x1F1F);
	bc(r, 0x0101);
	h(r, map_flags());
	fill();
}

} // namespace

// --- API ----------------------------------------------------------------------

bool say(Bus &bus, uint16_t id)
{
	Ref<uint8_t> count(bus, 0x411C);
	Ref<uint16_t> write_offset(bus, 0x411A);
	if (count >= 8)
		return false;
	bus.write16(text::TextArgs::kRing + write_offset, id);
	count = uint8_t(count + 1);
	write_offset = uint16_t((write_offset + 2) & 0x0F);
	Vars v(bus);
	v.mode = v.default_mode;
	v.answer = 0;
	v.menu_flags = 0;
	bus.charge(70);
	return true;
}

bool say(Bus &bus, uint16_t id, uint8_t mode)
{
	if (!say(bus, id))
		return false;
	Vars v(bus);
	const uint8_t def = v.default_mode;
	for (uint8_t field : { uint8_t(OPEN_MASK), uint8_t(CLOSE_MASK), uint8_t(REVEAL_MASK) })
		if ((mode & field) == 0)
			mode = uint8_t(mode | (def & field));
	v.mode = mode;
	bus.charge(60);
	return true;
}

AnswerTest answer_is(Bus &bus, uint8_t value)
{
	Vars v(bus);
	bus.charge(25);
	if (v.flags & PROMPT_UP)
		return { false, false };
	if (v.answer == 0)
		return { false, true };  // (Z is set by the compare with 0)
	return { true, v.answer == value };
}

void close(Bus &bus)
{
	Vars v(bus);
	bus.charge(40);
	if (!(v.flags & BOX_OPEN))
		return;
	task::Slot(bus, task::kDialogueSlot).resume_at(CLOSE);
	bus.write16(0x4118, 0);
	bus.write16(0x411A, 0);
	bus.write8(0x411C, 0);
}

// --- window set-up ------------------------------------------------------------

void init(Bus &bus, rom::Calls &rom)
{
	Regs &r = rom.regs();
	r.xwa = 0;
	for (uint32_t a = kVarsFirst; a < kVarsEnd; ++a)
		bus.write8(a, 0);
	r.xix = kVarsEnd;
	c(r, 0);
	bus.charge(400);
	Vars v(bus);
	v.style = 1;
	v.frame_set = 0;
	v.frame_set_shown = 0;
	v.window_kind = 0;
	setup_window(bus, rom);
	v.pos = 0x0E00;
	v.palette = 0;
	bus.write8(0x4165, 0x0A);  // (not read by the box; meaning unknown)
	v.text_x = 1;
	v.text_y = 1;
	v.row_width = 0x12;
	v.next_id = 0xFFFF;
	r.xix = START;
	task::Slot(bus, task::kDialogueSlot).resume_at(START);
}

void setup_window(Bus &bus, rom::Calls &rom)
{
	Regs &r = rom.regs();
	Vars v(bus);
	bus.charge(200);
	r.xix = kDefaultModes;
	a(r, v.style);
	a(r, bus.read8(kDefaultModes + int8_t(A(r))));
	v.default_mode = A(r);
	v.palette = 0;
	v.plane = 0;
	v.colours = 0x0103;
	a(r, v.window_kind);
	w(r, A(r));
	wa(r, lo16(r.xwa) & 0xF00F);
	if (A(r) != 0)  // low nibble: plane 2
		v.plane = display::PLANE2;
	if (W(r) == 0) {  // 2 text rows at the bottom
		v.rows = 2;
		v.text_tiles = 0x24;
		v.size = 0x0514;
		v.pos = 0x0E00;
		v.text_x = 1;
		v.text_y = 1;
		rom.window_palette_count(5);
	} else {  // 3 text rows, one cell higher
		v.rows = 3;
		v.text_tiles = 0x36;
		v.size = 0x0814;
		v.pos = 0x0D00;
		v.text_x = 1;
		v.text_y = 2;
		rom.window_palette_count(6);
	}
	a(r, v.frame_set);
	if (v.frame_set_shown == A(r))
		return;
	v.frame_set_shown = A(r);
	a(r, uint8_t(A(r) >> 4));  // the palette set
	if (bus.read8(kPaletteSet) != A(r)) {
		bus.write8(kPaletteSet, A(r));
		rom.window_palettes();
	}
	load_frame_glyphs(bus, r);
}

void load_frame_glyphs(Bus &bus, Regs &r)
{
	Vars v(bus);
	// tiles 6-8: the frame set's first three glyphs
	a(r, v.frame_set);
	frame_glyph(bus, r);
	r.xix = text::tile_address(TILE_NAME_BORDER);
	wa(r, 0x0103);  // the font's own colours
	h(r, 3);
	do {
		const uint16_t saved_bc = lo16(r.xbc);
		glyph(bus, r);
		bc(r, uint16_t(saved_bc + 1));
		h(r, uint8_t(H(r) - 1));
	} while (H(r));
	l(r, C(r));  // `ld HL,BC`: H = 0 already, so H = B
	h(r, B(r));
	bc(r, 0x40);  // tile 9: the blank
	glyph(bus, r);
	r.xix = text::tile_address(TILE_ARROW);
	bc(r, uint16_t(lo16(r.xhl) + 2));  // the arrow: the set's glyph 5
	glyph(bus, r);
	// 0x2068F4: the cursor is always frame set 0's glyph 6
	a(r, 0);
	frame_glyph(bus, r);
	bc(r, uint16_t(lo16(r.xbc) + 6));
	r.xix = text::tile_address(TILE_CURSOR);
	wa(r, 0x0103);
	glyph(bus, r);
	// tile 0 cleared
	r.xwa = 0;
	for (uint32_t i = 0; i < 16; ++i)
		bus.write8(text::kCharRam + i, 0);
	r.xix = text::kCharRam + 16;
}

void run_step(Bus &bus, rom::Calls &rom, Regs &r, uint32_t slot, uint32_t step) { Box(bus, rom, r, slot).run(step); }

} // namespace cf2::game::dialogue
