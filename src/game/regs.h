// SPDX-License-Identifier: MIT
// The CPU registers a ROM routine receives and returns, as plain values.
//
// Readable game code is written as ordinary C++ functions with typed arguments.
// Each one that replaces a ROM routine has a small register shim
// (src/game/routines.cpp) that reads the arguments out of Regs and writes the
// results back, following the ROM routine's register convention. Only the
// current register bank is visible, as for the routine itself.
#pragma once

#include <cstdint>

namespace cf2::game {

// F, the low byte of SR.
enum Flag : uint8_t {
	FLAG_C = 0x01,  // carry
	FLAG_N = 0x02,  // last operation was a subtraction
	FLAG_V = 0x04,  // overflow / parity
	FLAG_H = 0x10,  // half carry
	FLAG_Z = 0x40,  // zero
	FLAG_S = 0x80,  // sign
};

struct Regs {
	uint32_t xwa = 0, xbc = 0, xde = 0, xhl = 0;  // current bank
	uint32_t xix = 0, xiy = 0, xiz = 0;
	uint32_t xsp = 0;  // system stack pointer
	uint8_t f = 0;

	bool carry() const { return (f & FLAG_C) != 0; }
	void set_carry(bool on) { f = uint8_t(on ? (f | FLAG_C) : (f & ~FLAG_C)); }
};

// Register parts, named as in TLCS-900/H assembly: for XWA, WA is bits 0-15, A bits
// 0-7, W bits 8-15, QWA bits 16-31, QA bits 16-23, QW bits 24-31.
inline uint16_t lo16(uint32_t r) { return uint16_t(r); }
inline uint16_t hi16(uint32_t r) { return uint16_t(r >> 16); }
inline uint8_t byte0(uint32_t r) { return uint8_t(r); }
inline uint8_t byte1(uint32_t r) { return uint8_t(r >> 8); }
inline uint8_t byte2(uint32_t r) { return uint8_t(r >> 16); }
inline uint8_t byte3(uint32_t r) { return uint8_t(r >> 24); }
inline void set_lo16(uint32_t &r, uint16_t v) { r = (r & 0xffff0000u) | v; }
inline void set_hi16(uint32_t &r, uint16_t v) { r = (r & 0x0000ffffu) | (uint32_t(v) << 16); }
inline void set_byte0(uint32_t &r, uint8_t v) { r = (r & 0xffffff00u) | v; }
inline void set_byte1(uint32_t &r, uint8_t v) { r = (r & 0xffff00ffu) | (uint32_t(v) << 8); }
inline void set_byte2(uint32_t &r, uint8_t v) { r = (r & 0xff00ffffu) | (uint32_t(v) << 16); }
inline void set_byte3(uint32_t &r, uint8_t v) { r = (r & 0x00ffffffu) | (uint32_t(v) << 24); }

// Which register bits a routine may leave different from the ROM routine
// because no caller reads them (checked by cf2-fntest, randomised by
// cf2-gamecheck --poison to show the game does not depend on them).
struct RegMask {
	uint32_t xwa = 0, xbc = 0, xde = 0, xhl = 0, xix = 0, xiy = 0, xiz = 0;
	uint8_t f = 0;
};

} // namespace cf2::game
