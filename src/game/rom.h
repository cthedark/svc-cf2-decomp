// SPDX-License-Identifier: MIT
// ROM routines that readable code still calls, because the system they belong
// to has no readable version yet. Each wrapper names the routine, passes the
// registers it reads and runs it through Bus::call_rom (generated code in the
// game, the interpreter in cf2-fntest). When a system is rewritten, its
// wrapper here is replaced by a direct C++ call.
//
// Register conventions were read from the disassembly; the names describe what
// the routine is seen to do and are guesses where marked.
#pragma once

#include "bus.h"
#include "regs.h"

#include <cstdint>

namespace cf2::game::rom {

// Registers for a call from a routine that was entered with `entry`: the stack
// pointer and XIZ (the task slot) carry over, everything else is set by the
// wrapper. Values the ROM caller would leave in other registers by accident are
// not reproduced (no callee below reads them).
class Calls {
public:
	Calls(Bus &bus, const Regs &entry) : m_bus(bus), m_entry(entry) {}

	// Runs `addr` with `r` (XSP and XIZ taken from the entry registers).
	Regs call(uint32_t addr, Regs r)
	{
		r.xsp = m_entry.xsp;
		r.xiz = m_entry.xiz;
		if (!m_bus.call_rom(addr, r))
			m_failed = true;
		return r;
	}
	Regs with_wa(uint16_t wa) const
	{
		Regs r = m_entry;
		set_lo16(r.xwa, wa);
		return r;
	}

	// 0x207A09: sound effect / sound command WA (A = number, W = kind; 0x8000,
	// 0xFFC3 and 0xFFFF also reset the "current sound" word 0x5AFA). Goes to the
	// sound driver's request queue (0x26E8BD).
	void sound(uint16_t wa) { call(0x207A09, with_wa(wa)); }
	// 0x207A29: music / sound bank A, only when it differs from RAM 0x5AFE (guess:
	// the background music number). Goes to 0x26EA57.
	void music(uint8_t a) { call(0x207A29, with_wa(a)); }
	// 0x20735C: number of window palettes A (1-8, other values 8): sets RAM 0x4186
	// = 4 * A and reloads the window palettes (0x206FB6) when it changed.
	void window_palette_count(uint8_t a) { call(0x20735C, with_wa(a)); }
	// 0x206FB6: reload the window palette set RAM 0x4187 (through 0x2077DE).
	void window_palettes() { call(0x206FB6, m_entry); }
	// 0x20693A: start the window open/close animation task for the rectangle
	// pos (x | y << 8) / size (w | h << 8); H = 0 open / 1 close (bit 7: no
	// centre start), L = map flags; the task writes 0xFF to `done` when finished
	// (RAM byte, cleared here). Returns false (carry clear) when no task slot was
	// free (0x202486).
	bool window_animation(uint16_t pos, uint16_t size, uint8_t h, uint8_t l, uint32_t done)
	{
		Regs r = m_entry;
		set_lo16(r.xwa, pos);
		set_lo16(r.xbc, size);
		set_byte1(r.xhl, h);
		set_byte0(r.xhl, l);
		r.xde = done;
		return call(0x20693A, r).carry();
	}
	// 0x200F0A: erase a window rectangle (pos, size, map flags H): either a
	// display command 0x0B or, when 0x20BACC says so, a fill with entry DE = 0.
	void erase_window(uint16_t pos, uint16_t size, uint8_t flags)
	{
		Regs r = m_entry;
		set_lo16(r.xwa, pos);
		set_lo16(r.xbc, size);
		set_byte1(r.xhl, flags);
		set_lo16(r.xde, 0);
		call(0x200F0A, r);
	}
	// 0x200D03: draw a window frame (display command 6) at pos/size with frame
	// tile entry `entry` (tile 6 when its tile number is 0), map flags H.
	void window_frame(uint16_t pos, uint16_t size, uint16_t entry, uint8_t flags)
	{
		Regs r = m_entry;
		set_lo16(r.xwa, pos);
		set_lo16(r.xbc, size);
		set_lo16(r.xde, entry);
		set_byte1(r.xhl, flags);
		call(0x200D03, r);
	}

	bool failed() const { return m_failed; }

private:
	Bus &m_bus;
	Regs m_entry;
	bool m_failed = false;
};

} // namespace cf2::game::rom
