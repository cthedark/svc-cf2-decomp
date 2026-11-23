// SPDX-License-Identifier: MIT
// The dialogue box: the task in slot 0x4100 that shows text in the window at
// the bottom of the screen, page by page with a typewriter reveal, waits for a
// button, and runs yes/no prompts, choice lists and menus.
//
// How the rest of the game uses it (the API routines at 0x20680F-0x2068F4):
//   say(id)          queue a text id (up to 8, in the argument ring 0x4140 the
//                    insert codes also read) with the default mode;
//   say(id, mode)    the same with some mode fields changed;
//   answer()         after a prompt: 0 = still open, else the item chosen + 1;
//   close()          shut the box (0x20570A).
// The task picks ids up one by one. For each text: open the window (mode bits
// 0-1), draw the speaker's name label if the text starts with `08 xx`, draw up
// to 2 or 3 rows of the page into the window's tiles (renderer 0x205FE2), reveal
// them on the tilemap tile by tile (bits 4-5), then wait for A/B (bits 6-7), and
// so on page by page; prompts and menus hand over to the cursor steps. When no
// id is left the window closes (bits 2-3).
//
// Layout: the window's text area is tiles 10.. in character RAM (one row of
// `row_width` tiles per text row), shown on the scroll-plane map at
// `pos + text_offset`. Text, the frame and the cursor use the window palette
// `palette` (map entry bits 9-12). A localisation layer can change the layout
// through the variables WindowVars names (row width, rows, position) and feed
// text by id through text::string_address.
//
// Behaviour follows the ROM exactly (evidence: docs/notes-game.md, 2026-11-22).
// Systems not rewritten yet are called through rom::Calls (src/game/rom.h).
#pragma once

#include "bus.h"
#include "regs.h"
#include "rom.h"
#include "task.h"

#include <cstdint>

namespace cf2::game::dialogue {

// Mode byte (RAM 0x4114, per text; 0x4152 = the default for say()).
enum Mode : uint8_t {
	OPEN_MASK = 0x03,     // 0/2: draw the frame at once; 1: no frame (only clear the text area);
	                      // 3: open with the animation task
	CLOSE_MASK = 0x0C,    // 0/8: erase the window at the end; 4: keep it (and do not wait at the
	                      // end of the text); 0x0C: close with the animation
	REVEAL_MASK = 0x30,   // 0x00/0x30: reveal 1 tile per 4 frames; 0x20: 1 per frame;
	                      // 0x10: show the page at once, and B does not fast-forward
	WAIT_MASK = 0xC0,     // per page: 0x80 = wait for A/B with no arrow and no fast-forward;
	                      // at the end of the text: 0x40 = blink the arrow while waiting
};

// Flags byte (RAM 0x4150).
enum Flag : uint8_t {
	BOX_OPEN = 0x80,      // a text is being shown (set when an id is taken)
	PROMPT_UP = 0x40,     // a prompt / choice / menu is waiting for input
	PAGE_WAIT = 0x20,     // a page is drawn and waits for a button
	FAST_HELD = 0x10,     // B held on a menu whose c byte is 2
};

// Steps of the task (ROM continuation addresses stored in the slot).
enum Step : uint32_t {
	START = 0x205728,          // installed by init(): start-up sounds, then IDLE
	IDLE = 0x20573D,           // wait for a text id
	WAIT_OPEN = 0x2057C8,      // wait for the open animation
	PAGE = 0x205875,           // draw the page's rows into the window tiles
	REVEAL_ROW0 = 0x20599F,    // typewriter reveal, row 0 / 1 / 2
	REVEAL_ROW1 = 0x2059E0,
	REVEAL_ROW2 = 0x205A2D,
	WAIT_KEY_ONLY = 0x205AD1,  // page drawn: wait for A/B (mode wait 0x80)
	WAIT_KEY = 0x205ADC,       // page drawn: wait for A/B, B held fast-forwards
	FAST_DELAY = 0x205B04,     // B held: 7 frames, then the next page
	NEXT_PAGE = 0x205B09,      // clear the text area, go on with the text or the next id
	END_BLINK = 0x205BBA,      // text ended (mode wait 0x40): blink until A/B
	END_WAIT = 0x205BC9,       // text ended: wait for A/B
	CLOSE = 0x205BD9,          // no id left: close the window
	CLOSE_ERASED = 0x205C13,   // window erased: done
	WAIT_CLOSE = 0x205C34,     // wait for the close animation
	PROMPT_INPUT = 0x205C72,   // a prompt, choice list or menu: move the cursor, confirm/cancel
	CANCEL_MENU = 0x205DFD,    // B on a menu whose c byte is 0x10+: choose item c - 0x10
	ANSWER_DELAY = 0x205E1D,   // 16 frames after an answer
	AFTER_ANSWER = 0x205E38,   // next id, or close
};

// The dialogue variables, RAM 0x4100-0x417F (the task slot is 0x4100 itself).
struct Vars {
	Ref<uint8_t> timer;          // 0x410E: frame counter (reveal delay, blink phase); 0xFF = animation done
	Ref<uint8_t> reveal_speed;   // 0x410F: frames per revealed tile
	Ref<uint32_t> text;          // 0x4110: where the text goes on
	Ref<uint8_t> mode;           // 0x4114: Mode of the current text
	Ref<uint8_t> status;         // 0x4115: why drawing the page stopped (text::TextStatus)
	Ref<uint16_t> next_id;       // 0x4116: text id to show next, 0xFFFF = none
	Ref<uint8_t> row_used[3];    // 0x4120 / 0x4121 / 0x4125: tiles drawn in rows 0-2
	Ref<uint16_t> reveal_cell;   // 0x4122: map cell (x | y << 8) of the next revealed tile
	Ref<uint8_t> reveal_column;  // 0x4124
	Ref<uint16_t> reveal_entry;  // 0x4126: map entry of the next revealed tile
	Ref<uint8_t> reveal_flags;   // 0x4128: map flags for the reveal
	Ref<uint8_t> alt_prompt;     // 0x412A (also the renderer's second yes/no layout)
	Ref<uint8_t> speaker_line;   // 0x412B: 0xFF = the text starts with a speaker code
	Ref<uint16_t> speaker_box;   // 0x412C: speaker portrait object (0 = none)
	Ref<uint16_t> speaker_face;  // 0x412E: 0xFFFF = none
	Ref<uint8_t> speaker;        // 0x4132: speaker of this page (08 xx), 0xFF = none, 0x80 = no name
	Ref<uint8_t> speaker_shown;  // 0x4133: speaker whose name label is up
	Ref<uint8_t> flags;          // 0x4150: Flag
	Ref<uint8_t> answer;         // 0x4151: 0 = none yet, else chosen item + 1
	Ref<uint8_t> default_mode;   // 0x4152
	Ref<uint8_t> style;          // 0x4153: index of the default mode in the table at 0x205692
	Ref<uint8_t> window_kind;    // 0x4154: low nibble != 0: plane 2; high nibble != 0: 3-row window
	Ref<uint8_t> plane;          // 0x4155: 0 or display::PLANE2
	Ref<uint8_t> frame_set;      // 0x4156: frame glyph set (table 0x2056BA); high nibble: palette set
	Ref<uint8_t> frame_set_shown;// 0x4157
	Ref<uint8_t> rows;           // 0x4158: text rows (2 or 3); the renderer's window layout
	Ref<uint8_t> text_x;         // 0x415A: text area offset in the window (cells)
	Ref<uint8_t> text_y;         // 0x415B
	Ref<uint8_t> row_width;      // 0x415C: tiles per text row (18)
	Ref<uint8_t> text_tiles;     // 0x415D: tiles cleared per page (rows * 18)
	Ref<uint16_t> colours;       // 0x415E: paper << 8 | ink (0x0103)
	Ref<uint16_t> pos;           // 0x4160: window cell x | y << 8
	Ref<uint16_t> size;          // 0x4162: window w | h << 8
	Ref<uint8_t> palette;        // 0x4164: window palette (map entry bits 9-12)
	Ref<uint8_t> cursor;         // 0x416A: cursor item (renderer: initial cursor)
	Ref<uint8_t> cursor_shown;   // 0x416B: item the cursor is drawn at
	Ref<uint8_t> menu_c;         // 0x416C: menu header byte c: 0 = B moves the cursor, 1 = B answers "no",
	                             //         2 = B held sets FAST_HELD, 0x10+ = B chooses item c - 0x10
	Ref<uint8_t> menu_flags;     // 0x416D: bit 7 = cursor set by the caller, low nibble 1 = choices (09/0A)
	Ref<uint32_t> items;         // 0x4174: the item records (x y up down left right label 0B)
	RefArray<uint8_t> item_offset;  // 0x4178

	explicit Vars(Bus &b);
};

// Buttons (RAM 0x4FDA held, 0x4FDB pressed this tick, 0x4FDD direction with repeat).
constexpr uint32_t kPadHeld = 0x4FDA, kPadPressed = 0x4FDB, kPadRepeat = 0x4FDD;
constexpr uint8_t kButtonA = 0x10, kButtonB = 0x20;

// --- API (routines called from all over the game) -----------------------------

// 0x20680F: queues text id `id`; mode = default. False (nothing queued) when 8
// are queued already.
bool say(Bus &bus, uint16_t id);
// 0x206842: the same, then each mode field (bits 0-1, 2-3, 4-5) of `mode` that
// is 0 takes the default's; bits 6-7 come from `mode` alone.
bool say(Bus &bus, uint16_t id, uint8_t mode);
// 0x2068A4 / 0x2068BA: the answer is in and equals 1 / 2 (yes / no).
// `ready` = an answer is in (no prompt up and answer != 0).
struct AnswerTest {
	bool ready;
	bool equal;
};
AnswerTest answer_is(Bus &bus, uint8_t value);
// 0x20570A: if the box is open, drop the queued ids and go straight to CLOSE.
void close(Bus &bus);

// --- window set-up ------------------------------------------------------------

// These three leave the registers in `rom.regs()` as the ROM routines do.
// 0x205596: clears the dialogue variables, sets the defaults and installs the
// task (START).
void init(Bus &bus, rom::Calls &rom);
// 0x2055E9: the window for window_kind / style: default mode, plane, 2 or 3
// rows, position, size, palettes; frame glyphs when the frame set changed.
void setup_window(Bus &bus, rom::Calls &rom);
// 0x205504: loads the frame glyph set into tiles 4-9 (4 arrow, 5 cursor, 6-8
// frame, 9 blank) and clears tile 0.
void load_frame_glyphs(Bus &bus, Regs &r);

// --- the task -----------------------------------------------------------------

// Runs the step at `step` (an address in Step) for the task slot `slot`.
// `rom` runs the ROM systems the box uses (sound, window animation, palettes)
// on `r`, the CPU registers at the step's entry. ROM code that runs after a
// step reads registers it left (docs/notes-game.md, "Registers leak"), so `r`
// is left exactly as the ROM step leaves it (all but F).
void run_step(Bus &bus, rom::Calls &rom, Regs &r, uint32_t slot, uint32_t step);

} // namespace cf2::game::dialogue
