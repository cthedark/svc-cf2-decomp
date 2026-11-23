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

// Calls on the live CPU registers `regs` of the readable routine that makes
// them: each wrapper sets the registers the ROM caller sets before the call,
// the callee gets every other register as it is (ROM code may read leftovers),
// and `regs` is left as the callee leaves it, as after the ROM's own call.
// XSP stays the readable routine's entry stack pointer.
class Calls {
public:
	Calls(Bus &bus, Regs &regs) : m_bus(bus), m_r(regs), m_sp(regs.xsp) {}

	// Runs `addr` on the live registers.
	void call(uint32_t addr)
	{
		m_r.xsp = m_sp;
		if (!m_bus.call_rom(addr, m_r))
			m_failed = true;
		m_r.xsp = m_sp;
	}
	Regs &regs() { return m_r; }

	// 0x207A09: sound effect / sound command WA (A = number, W = kind; 0x8000,
	// 0xFFC3 and 0xFFFF also reset the "current sound" word 0x5AFA). Goes to the
	// sound driver's request queue (0x26E8BD).
	void sound(uint16_t wa)
	{
		set_lo16(m_r.xwa, wa);
		call(0x207A09);
	}
	// 0x207A29: music / sound bank A, only when it differs from RAM 0x5AFE (guess:
	// the background music number). Goes to 0x26EA57.
	void music(uint8_t a)
	{
		set_byte0(m_r.xwa, a);
		call(0x207A29);
	}
	// 0x20735C: number of window palettes A (1-8, other values 8): sets RAM 0x4186
	// = 4 * A and reloads the window palettes (0x206FB6) when it changed.
	void window_palette_count(uint8_t a)
	{
		set_byte0(m_r.xwa, a);
		call(0x20735C);
	}
	// 0x206FB6: reload the window palette set RAM 0x4187 (through 0x2077DE).
	void window_palettes() { call(0x206FB6); }
	// 0x20693A: start the window open/close animation task for the rectangle
	// pos (x | y << 8) / size (w | h << 8); H = 0 open / 1 close (bit 7: no
	// centre start), L = map flags; the task writes 0xFF to `done` when finished
	// (RAM byte, cleared here). Returns false (carry clear) when no task slot was
	// free (0x202486).
	bool window_animation(uint16_t pos, uint16_t size, uint8_t h, uint8_t l, uint32_t done)
	{
		set_lo16(m_r.xwa, pos);
		set_lo16(m_r.xbc, size);
		set_byte1(m_r.xhl, h);
		set_byte0(m_r.xhl, l);
		m_r.xde = done;
		call(0x20693A);
		return m_r.carry();
	}
	// 0x200F0A: erase a window rectangle (pos, size, map flags H): either a
	// display command 0x0B or, when 0x20BACC says so, a fill with entry DE = 0.
	void erase_window(uint16_t pos, uint16_t size, uint8_t flags)
	{
		set_lo16(m_r.xwa, pos);
		set_lo16(m_r.xbc, size);
		set_byte1(m_r.xhl, flags);
		set_lo16(m_r.xde, 0);
		call(0x200F0A);
	}
	// 0x200D03: draw a window frame (display command 6) at pos/size with frame
	// tile entry `entry` (tile 6 when its tile number is 0), map flags H.
	void window_frame(uint16_t pos, uint16_t size, uint16_t entry, uint8_t flags)
	{
		set_lo16(m_r.xwa, pos);
		set_lo16(m_r.xbc, size);
		set_lo16(m_r.xde, entry);
		set_byte1(m_r.xhl, flags);
		call(0x200D03);
	}

	bool failed() const { return m_failed; }

private:
	Bus &m_bus;
	Regs &m_r;
	uint32_t m_sp;
	bool m_failed = false;
};

} // namespace cf2::game::rom
