// SPDX-License-Identifier: MIT
// Register shims for the dialogue box (dialogue.h) and the display queue
// (display.h). Evidence for each convention: docs/notes-game.md (2026-11-22).
#include "dialogue.h"
#include "display.h"
#include "rom.h"
#include "routines.h"

namespace cf2::game {

namespace {

constexpr uint8_t kAllFlags = 0xff;

// Task steps: entered with XIZ = the task slot (0x4100) by the main loop's
// `call (XIZ)`, by a jump from another step, or by a call. Registers survive
// from one tick to the next (the main loop and most code set only what they
// use), so what a step leaves flows on into later code, and some of it reads
// leftovers: the task list set-up stores the XDE it gets as slot 0x4080's
// resume address (0x20270D), and the duel task at 0x239F59 compares a leftover
// L with QL (docs/notes-game.md). So the steps leave every register as the ROM
// does; only F is left different (poisoned by cf2-gamecheck: no reader).
constexpr RegMask kStepUnused{ .f = kAllFlags };

template <uint32_t Step>
void run_dialogue_step(Regs &r, Bus &bus)
{
	rom::Calls rom(bus, r);
	dialogue::run_step(bus, rom, r, r.xiz, Step);
}

// 0x2009DB / 0x200A31: a fill / fill-run display command. WA = cell (x | y <<
// 8), BC = cols | rows << 8, DE = map entry, H = map flags. Out: WA = the map
// address (scrolled), XIX = the queue pointer (zero-extended; after the command
// when queued), L = the address's high byte & 0x98, carry = queued. Drawn at
// once (flag NOW): XWA = the row after the last (zero-extended), XIX = the
// entry after the last cell, D = the first cell's offset in the row, E = the
// offset after the last cell, H = cols, BC = 0, carry clear. The rest is kept.
template <display::Command Cmd>
void run_fill(Regs &r, Bus &bus)
{
	const uint8_t cols = byte0(r.xbc);
	const display::FillRegs o =
	    display::fill_cmd(bus, Cmd, byte0(r.xwa), byte1(r.xwa), cols, byte1(r.xbc), lo16(r.xde), byte1(r.xhl));
	set_lo16(r.xwa, o.addr);
	r.xix = o.ptr;
	r.set_carry(o.queued);
	if (o.full)
		return;
	set_byte0(r.xhl, o.high);
	if (o.queued)
		return;
	r.xwa = o.row;
	r.xix = o.entry;
	set_lo16(r.xde, uint16_t(o.first << 8 | o.last));
	set_byte1(r.xhl, cols);
	set_lo16(r.xbc, 0);
}

// 0x20680F: WA = text id -> carry = queued. Other registers kept (XIY is saved).
void run_say(Regs &r, Bus &bus) { r.set_carry(dialogue::say(bus, lo16(r.xwa))); }
// 0x206842: WA = text id, QA = mode fields -> carry = queued.
void run_say_mode(Regs &r, Bus &bus) { r.set_carry(dialogue::say(bus, lo16(r.xwa), byte2(r.xwa))); }

// 0x2068A4 / 0x2068BA: carry = an answer is in, Z = it is 1 / 2. With no answer
// yet Z tells "prompt still up" (Z clear) from "nothing asked" (Z set).
template <uint8_t Value>
void run_answer_is(Regs &r, Bus &bus)
{
	const dialogue::AnswerTest t = dialogue::answer_is(bus, Value);
	r.set_carry(t.ready);
	r.f = uint8_t(t.equal ? (r.f | FLAG_Z) : (r.f & ~FLAG_Z));
}

// 0x20570A: close the box. XIX is kept (callers jump through it afterwards);
// when the box was open XWA is left as 0x00200000 (lda XWA,0x205BD9; ld WA,0).
void run_close(Regs &r, Bus &bus)
{
	const bool open = (bus.read8(0x4150) & dialogue::BOX_OPEN) != 0;
	dialogue::close(bus);
	if (open)
		r.xwa = 0x00200000;
}

// (0x2068D0 "set the cursor, keep it" and 0x2068DA "get the cursor" have no
// callers in the ROM: dead code, not listed.)

// Window set-up: every register but F as the ROM leaves it, as for the steps.
constexpr RegMask kSetupUnused = kStepUnused;
void run_init(Regs &r, Bus &bus)
{
	rom::Calls rom(bus, r);
	dialogue::init(bus, rom);
}
void run_setup_window(Regs &r, Bus &bus)
{
	rom::Calls rom(bus, r);
	dialogue::setup_window(bus, rom);
}
void run_load_frame_glyphs(Regs &r, Bus &bus) { dialogue::load_frame_glyphs(bus, r); }

// 0x200158 / 0x2025BB: exact registers (the walk hands them from step to step).
void run_task_list(Regs &r, Bus &bus) { task::run_list(bus, r); }
void run_free_record(Regs &r, Bus &bus) { task::free_record(bus, r); }

} // namespace

const std::vector<Routine> &dialogue_routines()
{
	using namespace dialogue;
	static const std::vector<Routine> kDialogue = {
	{ START, "dialogue.start", "dialogue", run_dialogue_step<START>, kStepUnused, "box task start: sounds, then idle" },
	{ IDLE, "dialogue.idle", "dialogue", run_dialogue_step<IDLE>, kStepUnused, "box task: take a text id, open the window" },
	{ WAIT_OPEN, "dialogue.wait_open", "dialogue", run_dialogue_step<WAIT_OPEN>, kStepUnused, "box task: wait for the open animation" },
	{ PAGE, "dialogue.page", "dialogue", run_dialogue_step<PAGE>, kStepUnused, "box task: draw a page, start the reveal" },
	{ REVEAL_ROW0, "dialogue.reveal_row0", "dialogue", run_dialogue_step<REVEAL_ROW0>, kStepUnused, "box task: reveal row 0" },
	{ REVEAL_ROW1, "dialogue.reveal_row1", "dialogue", run_dialogue_step<REVEAL_ROW1>, kStepUnused, "box task: reveal row 1" },
	{ REVEAL_ROW2, "dialogue.reveal_row2", "dialogue", run_dialogue_step<REVEAL_ROW2>, kStepUnused, "box task: reveal row 2" },
	{ WAIT_KEY_ONLY, "dialogue.wait_key_only", "dialogue", run_dialogue_step<WAIT_KEY_ONLY>, kStepUnused, "box task: wait for A/B" },
	{ WAIT_KEY, "dialogue.wait_key", "dialogue", run_dialogue_step<WAIT_KEY>, kStepUnused, "box task: wait for A/B, arrow, B fast-forward" },
	{ FAST_DELAY, "dialogue.fast_delay", "dialogue", run_dialogue_step<FAST_DELAY>, kStepUnused, "box task: fast-forward delay" },
	{ NEXT_PAGE, "dialogue.next_page", "dialogue", run_dialogue_step<NEXT_PAGE>, kStepUnused, "box task: clear, next page or text" },
	{ END_BLINK, "dialogue.end_blink", "dialogue", run_dialogue_step<END_BLINK>, kStepUnused, "box task: end of text, blink until A/B" },
	{ END_WAIT, "dialogue.end_wait", "dialogue", run_dialogue_step<END_WAIT>, kStepUnused, "box task: end of text, wait for A/B" },
	{ CLOSE, "dialogue.close", "dialogue", run_dialogue_step<CLOSE>, kStepUnused, "box task: close the window" },
	{ CLOSE_ERASED, "dialogue.close_erased", "dialogue", run_dialogue_step<CLOSE_ERASED>, kStepUnused, "box task: closed" },
	{ WAIT_CLOSE, "dialogue.wait_close", "dialogue", run_dialogue_step<WAIT_CLOSE>, kStepUnused, "box task: wait for the close animation" },
	{ PROMPT_INPUT, "dialogue.prompt_input", "dialogue", run_dialogue_step<PROMPT_INPUT>, kStepUnused, "box task: prompt/menu cursor and answer" },
	{ CANCEL_MENU, "dialogue.cancel_menu", "dialogue", run_dialogue_step<CANCEL_MENU>, kStepUnused, "box task: B on a menu chooses item c-0x10" },
	{ ANSWER_DELAY, "dialogue.answer_delay", "dialogue", run_dialogue_step<ANSWER_DELAY>, kStepUnused, "box task: delay after an answer" },
	{ AFTER_ANSWER, "dialogue.after_answer", "dialogue", run_dialogue_step<AFTER_ANSWER>, kStepUnused, "box task: next text or close" },
	{ 0x20680F, "dialogue.say", "dialogue", run_say, { .f = uint8_t(kAllFlags & ~FLAG_C) }, "queue text id WA (default mode) -> carry" },
	{ 0x206842, "dialogue.say_mode", "dialogue", run_say_mode, { .f = uint8_t(kAllFlags & ~FLAG_C) }, "queue text id WA, mode fields QA -> carry" },
	{ 0x2068A4, "dialogue.answered_yes", "dialogue", run_answer_is<1>, { .f = uint8_t(kAllFlags & ~(FLAG_C | FLAG_Z)) }, "carry = answered, Z = answer 1" },
	{ 0x2068BA, "dialogue.answered_no", "dialogue", run_answer_is<2>, { .f = uint8_t(kAllFlags & ~(FLAG_C | FLAG_Z)) }, "carry = answered, Z = answer 2" },
	{ 0x20570A, "dialogue.close_box", "dialogue", run_close, { .f = kAllFlags }, "if the box is open: drop queued ids, close" },
	{ 0x205596, "dialogue.init", "window", run_init, kSetupUnused, "clear the box variables, defaults, install the task" },
	{ 0x2055E9, "dialogue.setup_window", "window", run_setup_window, kSetupUnused, "window layout for 0x4154/0x4153, palettes, frame glyphs" },
	{ 0x205504, "dialogue.frame_glyphs", "window", run_load_frame_glyphs, kSetupUnused, "frame glyph set 0x4156 into tiles 4-9, clear tile 0" },
	{ 0x2009DB, "display.fill", "display", run_fill<display::FILL>, { .f = uint8_t(kAllFlags & ~FLAG_C) }, "fill command: cell WA, size BC, entry DE, flags H -> carry = queued" },
	{ 0x200A31, "display.fill_run", "display", run_fill<display::FILL_RUN>, { .f = uint8_t(kAllFlags & ~FLAG_C) }, "fill-run command (entry counts up per cell)" },
	{ 0x200158, "task.run_list", "task", run_task_list, {}, "one tick of the task list (each record's step, kills)" },
	{ 0x2025BB, "task.free_record", "task", run_free_record, {}, "unlink record XIZ, give it back to its pool" },
	};
	return kDialogue;
}

} // namespace cf2::game
