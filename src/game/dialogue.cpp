// SPDX-License-Identifier: MIT
// The dialogue box task (ROM 0x205596-0x205FD6) and its API (0x20680F-0x2068F4).
// Each step is the ROM code from one continuation address up to its RET; ROM
// addresses are given at each piece. Evidence: docs/notes-game.md (2026-11-22).
#include "dialogue.h"

#include "display.h"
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

uint8_t lo(uint16_t v) { return uint8_t(v); }
uint8_t hi(uint16_t v) { return uint8_t(v >> 8); }

// 0x205696: the first glyph of frame set `set` (low nibble).
uint16_t frame_glyph(Bus &bus, uint8_t set) { return bus.read16(kFrameSets + 2u * (set & 0x0F)); }

// 0x205554: a glyph's address through the font descriptor at 0x28D000.
uint32_t font_glyph(Bus &bus, uint16_t glyph)
{
	const uint32_t desc = bus.read32(kFontDescriptor);
	return bus.read32(desc + 2) + uint16_t(glyph << 4);
}

// 0x2067D5: copies glyph `glyph` unchanged into `count` tiles from `first`.
void fill_tiles(Bus &bus, uint16_t first, uint8_t count, uint16_t glyph)
{
	const uint32_t src = font_glyph(bus, glyph);
	uint32_t dest = uint16_t(0xA000 + uint16_t(first << 4));
	unsigned n = count ? count : 256;
	do {
		for (uint32_t i = 0; i < 16; ++i)
			bus.write8(dest + i, bus.read8(src + i));
		dest += 16;
		bus.charge(kTileCopyCost);
	} while (--n);
}

class Box {
public:
	Box(Bus &bus, rom::Calls &rom, uint32_t slot) : m_bus(bus), m_rom(rom), v(bus), m_slot(bus, slot) {}

	void run(uint32_t step);

private:
	Bus &m_bus;
	rom::Calls &m_rom;
	Vars v;
	task::Slot m_slot;

	void resume_at(Step s) { m_slot.resume_at(s); }
	uint8_t map_flags() const { return uint8_t(v.plane | display::SCROLLED); }
	// A map entry in the window's palette.
	uint16_t entry(uint16_t tile) const { return uint16_t((uint16_t(uint8_t(v.palette << 1)) << 8) + tile); }
	uint8_t pressed() const { return m_bus.read8(kPadPressed) & (kButtonA | kButtonB); }
	bool b_held() const { return (m_bus.read8(kPadHeld) & kButtonB) != 0; }
	uint8_t text_cell_x() const { return uint8_t((lo(v.pos) + v.text_x) & 0x1F); }
	uint8_t text_cell_y() const { return uint8_t((hi(v.pos) + v.text_y) & 0x1F); }

	void idle();
	void wait_open();
	void opened();
	void begin_text();
	void new_page();
	void page();
	void reveal_row(int row);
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
	void cursor_moved();
	void move_cursor(uint8_t dirs);
	void cursor_blink();
	void draw_cursor_at(uint8_t item, uint16_t tile);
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
	void scan_speaker(uint32_t p);
	void set_backdrop();
};

void Box::run(uint32_t step)
{
	m_bus.charge(kStepCost);
	switch (Step(step)) {
	case START:
		m_rom.music(kMusicDialogue);
		m_rom.sound(SND_OPEN);
		resume_at(IDLE);
		return;
	case IDLE: return idle();
	case WAIT_OPEN: return wait_open();
	case PAGE: return page();
	case REVEAL_ROW0: return reveal_row(0);
	case REVEAL_ROW1: return reveal_row(1);
	case REVEAL_ROW2: return reveal_row(2);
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

// 0x20573D: take the next text id and open the window for it.
void Box::idle()
{
	uint16_t id = 0;
	if (!text::TextArgs(m_bus).next(id))
		return;
	v.flags = uint8_t(v.flags | BOX_OPEN);
	v.next_id = id;
	v.alt_prompt = 0;
	v.speaker_box = 0;
	v.speaker_face = 0xFFFF;
	v.speaker_line = 0;
	v.speaker = 0xFF;
	v.speaker_shown = 0xFF;
	if (m_bus.read8(text::string_address(m_bus, id)) == text::SPEAKER)
		v.speaker_line = 0xFF;
	switch (v.mode & OPEN_MASK) {
	case 1:  // 0x2057E2: no frame, only clear the text area
		display::fill(m_bus, uint8_t(lo(v.pos) + v.text_x), uint8_t(hi(v.pos) + v.text_y), v.row_width,
		              uint8_t(v.rows * 2 - 1), entry(TILE_BLANK), map_flags());
		return begin_text();
	case 3:  // 0x2057A9: the open animation; wait for it
		m_rom.window_animation(v.pos, v.size, 0, uint8_t(v.palette << 1), v.timer.addr());
		resume_at(WAIT_OPEN);
		return wait_open();
	default:  // the frame at once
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
	if (v.default_mode == v.mode)
		m_rom.sound(SND_PAGE);
	begin_text();
}

// 0x20580F: start the text `next_id`.
void Box::begin_text()
{
	v.text = text::string_address(m_bus, v.next_id);
	v.next_id = 0xFFFF;
	v.status = 0;
	new_page();
}

// 0x205825: blank the text tiles; a new speaker gets the name label's border.
void Box::new_page()
{
	scan_speaker(v.text);
	fill_tiles(m_bus, TILE_TEXT, v.text_tiles, 0x40);
	if (v.speaker != v.speaker_shown) {
		display::fill(m_bus, uint8_t(lo(v.pos) + 1), hi(v.pos), 7, 1, entry(TILE_EDGE), map_flags());
		display::fill(m_bus, lo(v.pos), hi(v.pos), 1, 1, entry(TILE_NAME_BORDER), map_flags());
	}
	resume_at(PAGE);
}

// 0x205FB3: the speaker of the page: an `08 xx` before the first glyph.
// (Code 17 skips the byte after it here, though it takes no byte in the text.)
void Box::scan_speaker(uint32_t p)
{
	for (;;) {
		const uint8_t c = m_bus.read8(p++);
		if (c >= text::FIRST_GLYPH || c <= text::PAGE_LAST)
			return;  // a glyph or the end of the string
		if (c == text::SPEAKER)
			v.speaker = m_bus.read8(p++);
		else if (c == 0x17)
			++p;
	}
}

// 0x206ABC: when the backdrop effect is on, it covers the window rectangle.
void Box::set_backdrop()
{
	if (m_bus.read8(kBackdropOn) == 0)
		return;
	const uint8_t x0 = lo(v.pos), y0 = hi(v.pos);
	const uint8_t x1 = uint8_t(x0 + lo(v.size) - 1), y1 = uint8_t(y0 + hi(v.size) - 1);
	if (x0 == x1 || y0 == y1)
		return;
	m_bus.write32(kBackdropRect, uint32_t(x0) | uint32_t(y0) << 8 | uint32_t(x1) << 16 | uint32_t(y1) << 24);
}

// 0x205875: draw the page: up to `rows` rows of text, one renderer call per row
// (each row is its own text area of `row_width` tiles).
void Box::page()
{
	m_bus.charge(kPageCost);
	for (auto &w : v.row_used)
		w = 0;
	const uint16_t c = v.colours;
	const uint8_t width = v.row_width;
	uint32_t src = v.text;
	auto draw_row = [&](uint16_t first_tile) {
		text::TextArea a;
		a.capacity = width;
		a.row_width = width;
		a.dest = text::tile_address(first_tile);
		a.colours = { hi(c), lo(c) };
		const text::TextResult r = text::draw_text(m_bus, src, a);
		src = r.next;
		return r;
	};
	// A yes/no prompt reports its label width for the row it sits in.
	auto prompt_row = [&](uint8_t w) {
		v.row_used[1] = w;
		if (v.rows != 2) {
			v.row_used[1] = 0;
			v.row_used[2] = w;
		}
	};
	text::TextResult r = draw_row(TILE_TEXT);
	if (r.status != text::TEXT_CHOICES) {
		v.row_used[0] = r.width;
		if (r.status == text::TEXT_YES_NO) {
			prompt_row(r.width);
		} else if (r.status != text::TEXT_END) {
			r = draw_row(uint16_t(TILE_TEXT + width));
			if (r.status != text::TEXT_CHOICES) {
				v.row_used[1] = r.width;
				if (v.rows != 2 && r.status != text::TEXT_END) {
					if (r.status == text::TEXT_YES_NO) {
						v.row_used[1] = 0;
						v.row_used[2] = r.width;
					} else {
						r = draw_row(uint16_t(TILE_TEXT + uint8_t(width * 2)));
						v.row_used[2] = r.width;
					}
				}
			}
		}
	}
	v.status = r.status;
	v.text = src;

	// 0x205912: a new speaker's name label
	if (v.speaker_shown != v.speaker) {
		v.speaker_shown = v.speaker;
		draw_speaker_label(m_bus);
		display::fill_run(m_bus, lo(v.pos), hi(v.pos), 8, 1, entry(TILE_NAME), map_flags());
	}

	// 0x20593F: the reveal starts at row 0's first cell
	v.reveal_cell = uint16_t(text_cell_x() | text_cell_y() << 8);
	v.reveal_entry = entry(TILE_TEXT);
	v.reveal_column = 0;
	v.reveal_flags = map_flags();
	const uint8_t reveal = v.mode & REVEAL_MASK;
	if (reveal == 0x10 || v.status == text::TEXT_CHOICES)
		return reveal_all();
	v.timer = 1;
	v.reveal_speed = reveal == 0x20 ? 1 : 4;
	resume_at(REVEAL_ROW0);
	reveal_row(0);
}

// 0x20599F / 0x2059E0 / 0x205A2D: reveal row `row` tile by tile; then set up
// the next row (0x2059AA, 0x2059F3) or finish the page.
void Box::reveal_row(int row)
{
	m_bus.charge(kRevealCost);
	for (;; ++row) {
		if (v.row_used[row] > v.reveal_column)
			return reveal_tile();
		if (row == 2 || (row == 1 && v.rows == 2))
			return after_page();
		const uint8_t next = uint8_t(row + 1);
		const uint8_t y = uint8_t((hi(v.pos) + v.text_y + 2 * next) & 0x1F);
		v.reveal_cell = uint16_t(text_cell_x() | y << 8);
		const uint8_t tile = uint8_t(TILE_TEXT + uint8_t(v.row_width * next));
		v.reveal_entry = uint16_t(uint16_t(uint8_t(v.palette << 1)) << 8 | tile);
		v.reveal_column = 0;
		resume_at(next == 1 ? REVEAL_ROW1 : REVEAL_ROW2);
	}
}

// 0x205EE8: every `reveal_speed` frames, one more tile on the map.
void Box::reveal_tile()
{
	v.timer = uint8_t(v.timer - 1);
	if (v.timer != 0)
		return;
	v.timer = v.reveal_speed;
	const uint16_t cell = v.reveal_cell;
	display::fill_run(m_bus, lo(cell), hi(cell), 1, 1, v.reveal_entry, v.reveal_flags);
	v.reveal_cell = uint16_t((cell & 0xFF00) | uint8_t(cell + 1));
	v.reveal_column = uint8_t(v.reveal_column + 1);
	v.reveal_entry = uint16_t(v.reveal_entry + 1);
}

// 0x205A3A: the whole page at once, row by row (rows are 2 map rows apart).
void Box::reveal_all()
{
	const uint8_t w = v.row_width;
	const uint16_t cell = v.reveal_cell, e = v.reveal_entry;
	for (uint8_t row = 0; row < (v.rows == 2 ? 2 : 3); ++row) {
		const uint16_t e_row = uint16_t((e & 0xFF00) | uint8_t(e + w * row));
		display::fill_run(m_bus, lo(cell), uint8_t(hi(cell) + 2 * row), w, 1, e_row, v.reveal_flags);
	}
	after_page();
}

// 0x205A8D: the page is up. Prompts go to the cursor steps; otherwise wait for
// a button, taking the next id first if the text ended.
void Box::after_page()
{
	if (v.status == text::TEXT_YES_NO || v.status == text::TEXT_CHOICES)
		return prompt();
	v.flags = uint8_t(v.flags | PAGE_WAIT);
	if (v.status == text::TEXT_END) {
		uint16_t id = 0;
		if (!text::TextArgs(m_bus).next(id))
			return end_of_text();
		v.next_id = id;
	}
	v.timer = 0;
	resume_at((v.mode & WAIT_MASK) == 0x80 ? WAIT_KEY_ONLY : WAIT_KEY);
}

// 0x205AD1
void Box::wait_key_only()
{
	if (pressed())
		next_page();
}

// 0x205ADC: wait for A/B with the arrow blinking; holding B fast-forwards
// after 7 frames (not in the instant reveal mode).
void Box::wait_key()
{
	if (pressed())
		return next_page();
	if ((v.mode & REVEAL_MASK) == 0x10 || !b_held())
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
	const uint16_t blank = v.colours == 0x0103 ? TILE_BLANK : 0;
	display::fill(m_bus, text_cell_x(), text_cell_y(), v.row_width, uint8_t(v.rows * 2 - 1), entry(blank),
	              v.reveal_flags);
	draw_arrow(FLIP_V | TILE_EDGE);
	v.flags = uint8_t(v.flags & ~PAGE_WAIT);
	if (v.next_id == 0xFFFF)
		new_page();
	else
		begin_text();
}

// 0x205B90: no text left.
void Box::end_of_text()
{
	v.timer = 0;
	resume_at(END_BLINK);
	if ((v.mode & WAIT_MASK) == 0x40)
		return;
	if ((v.mode & CLOSE_MASK) == 4)
		return done();
	resume_at(END_WAIT);
}

// 0x205BBA
void Box::end_blink()
{
	if (!pressed())
		return blink_arrow();
	draw_arrow(FLIP_V | TILE_EDGE);
	m_rom.sound(SND_PAGE);
	close_window();
}

// 0x205BC9
void Box::end_wait()
{
	if (!pressed())
		return;
	m_rom.sound(SND_PAGE);
	close_window();
}

// 0x205BD9: close as the mode says.
void Box::close_window()
{
	switch (v.mode & CLOSE_MASK) {
	case 4:
		return done();
	case 0x0C:  // 0x205C15
		m_rom.window_animation(v.pos, v.size, 1, uint8_t(v.palette << 1), v.timer.addr());
		resume_at(WAIT_CLOSE);
		return wait_close();
	default:
		m_rom.erase_window(v.pos, v.size, map_flags());
		m_bus.write32(kBackdropRect, 0xFFFFFFFF);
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
	v.alt_prompt = 0;
	v.speaker_line = 0;
	v.flags = uint8_t(v.flags & 0x1F);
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
	const uint8_t c = v.menu_c;
	const uint8_t buttons = m_bus.read8(kPadPressed);
	if (buttons & kButtonA)
		return confirm();
	if (buttons & kButtonB) {
		if (c == 0)
			return move_cursor(m_bus.read8(kPadRepeat) & 0x0F);
		if (c == 1)
			return cancel_no();
		if (c >= 0x10)
			return cancel_menu();
	}
	if (c == 2 && b_held()) {
		v.flags = uint8_t(v.flags | FAST_HELD);
		return cursor_blink();
	}
	move_cursor(m_bus.read8(kPadRepeat) & 0x0F);
}

// 0x205CAE: the item record's movement bytes (up, down, left, right) give the
// item each direction leads to; the lowest pressed direction counts.
void Box::move_cursor(uint8_t dirs)
{
	if (!dirs)
		return cursor_blink();
	uint8_t d = 0;
	while (!((dirs >> d) & 1))
		++d;
	const uint32_t item = v.items + v.item_offset[v.cursor];
	const uint8_t to = m_bus.read8(item + 2 + d);
	if (to == v.cursor)
		return cursor_blink();
	v.cursor = to;
	cursor_moved();
}

// 0x205CEA
void Box::cursor_moved()
{
	if (v.cursor_shown != v.cursor) {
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
	const uint8_t t = uint8_t((v.timer + 1) & 0x1F);
	v.timer = t;
	if (t & 0x10)
		return;
	draw_cursor_at(v.cursor, TILE_CURSOR);
}

// The cursor cell of item `item`: one cell left of its label, rows 2 map rows apart.
void Box::draw_cursor_at(uint8_t item, uint16_t tile)
{
	const uint32_t rec = v.items + v.item_offset[item];
	const uint8_t x = uint8_t((lo(v.pos) + v.text_x + m_bus.read8(rec) - 1) & 0x1F);
	const uint8_t y = uint8_t((hi(v.pos) + v.text_y + 2 * m_bus.read8(rec + 1)) & 0x1F);
	display::fill(m_bus, x, y, 1, 1, entry(tile), map_flags());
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
	m_rom.sound(SND_ANSWER);
	if ((v.menu_flags & 0x0F) == 1) {
		m_rom.sound(SND_CONFIRM);
		v.answer = 1;
	} else {
		m_rom.sound(v.cursor == 0 ? SND_CONFIRM : SND_CANCEL);
		v.answer = uint8_t(v.cursor + 1);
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
	if ((v.menu_flags & 0x0F) != 1)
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
	v.cursor = uint8_t(v.menu_c - 0x10);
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
	if ((v.mode & CLOSE_MASK) == 4)
		return after_answer();
	erase_cursor();
	resume_at(AFTER_ANSWER);
}

// 0x205E38: a text id queued after the prompt is shown next; else close.
void Box::after_answer()
{
	uint16_t id = 0;
	if (!text::TextArgs(m_bus).next(id))
		return close_window();
	v.next_id = id;
	resume_at(NEXT_PAGE);
}

// 0x205E4A: the "more" arrow blinks, 16 frames each way.
void Box::blink_arrow()
{
	m_bus.charge(kBlinkCost);
	const uint8_t t = uint8_t((v.timer + 1) & 0x1F);
	v.timer = t;
	draw_arrow((t & 0x10) ? uint16_t(FLIP_V | TILE_EDGE) : uint16_t(TILE_ARROW));
}

// 0x205E61: the arrow cell is in the window's bottom edge, column 17.
void Box::draw_arrow(uint16_t tile)
{
	const uint8_t x = uint8_t((lo(v.pos) + 0x11) & 0x1F);
	const uint8_t y = uint8_t((hi(v.pos) + v.rows * 2 + v.text_y - 1) & 0x1F);
	display::fill(m_bus, x, y, 1, 1, entry(tile), map_flags());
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
	for (uint32_t a = kVarsFirst; a < kVarsEnd; ++a)
		bus.write8(a, 0);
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
	task::Slot(bus, task::kDialogueSlot).resume_at(START);
}

void setup_window(Bus &bus, rom::Calls &rom)
{
	Vars v(bus);
	bus.charge(200);
	v.default_mode = bus.read8(kDefaultModes + uint32_t(int8_t(uint8_t(v.style))));
	v.palette = 0;
	v.plane = 0;
	v.colours = 0x0103;
	const uint8_t kind = v.window_kind;
	if (kind & 0x0F)
		v.plane = display::PLANE2;
	if ((kind & 0xF0) == 0) {  // 2 text rows at the bottom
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
	const uint8_t set = v.frame_set;
	if (v.frame_set_shown == set)
		return;
	v.frame_set_shown = set;
	const uint8_t palettes = uint8_t(set >> 4);
	if (bus.read8(kPaletteSet) != palettes) {
		bus.write8(kPaletteSet, palettes);
		rom.window_palettes();
	}
	load_frame_glyphs(bus);
}

void load_frame_glyphs(Bus &bus)
{
	Vars v(bus);
	const uint16_t base = frame_glyph(bus, v.frame_set);
	const text::Colours font{ 1, 3 };
	for (uint16_t i = 0; i < 3; ++i)
		text::draw_glyph(bus, text::tile_address(uint16_t(TILE_NAME_BORDER + i)), uint16_t(base + i), font);
	text::draw_glyph(bus, text::tile_address(TILE_BLANK), 0x40, font);
	text::draw_glyph(bus, text::tile_address(TILE_ARROW), uint16_t(base + 5), font);
	load_cursor_glyph(bus);
	for (uint32_t i = 0; i < 16; ++i)
		bus.write8(text::kCharRam + i, 0);
}

void load_arrow_glyph(Bus &bus)
{
	Vars v(bus);
	text::draw_glyph(bus, text::tile_address(TILE_ARROW), uint16_t(frame_glyph(bus, v.frame_set) + 5), { 1, 3 });
}

void load_cursor_glyph(Bus &bus)
{
	text::draw_glyph(bus, text::tile_address(TILE_CURSOR), uint16_t(frame_glyph(bus, 0) + 6), { 1, 3 });
}

void draw_speaker_label(Bus &bus)
{
	Vars v(bus);
	const uint16_t base = frame_glyph(bus, v.frame_set);
	fill_tiles(bus, TILE_NAME, 1, base);
	fill_tiles(bus, TILE_NAME + 1, 7, uint16_t(base + 1));
	if (v.speaker == kNoSpeakerName)
		return;
	uint32_t name = text::string_address(bus, uint16_t(kSpeakerNames + v.speaker));
	const uint16_t c = v.colours;
	const text::Colours colours{ hi(c), lo(c) };
	text::draw_glyph(bus, text::tile_address(TILE_NAME), uint16_t(base + 3), colours);
	text::TextArea a;
	a.dest = text::tile_address(TILE_NAME + 1);
	a.capacity = 0x0E;
	a.row_width = 0;
	a.colours = colours;
	text::draw_name(bus, name, a);
	text::draw_glyph(bus, a.dest, uint16_t(base + 4), colours);
}

void run_step(Bus &bus, rom::Calls &rom, uint32_t slot, uint32_t step) { Box(bus, rom, slot).run(step); }

} // namespace cf2::game::dialogue
