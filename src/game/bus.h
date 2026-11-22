// SPDX-License-Identifier: MIT
// How readable game code (src/game/) touches the machine: a byte bus over the
// TLCS-900/H address space, and typed references to work-RAM variables.
//
// The game code never sees the CPU core. Two buses implement this interface:
//   - the recompiled runtime's bus (src/recomp_rt/override.cpp), which goes
//     through the CPU's own memory access, so a hand-written routine behaves like
//     the ROM routine it replaces;
//   - cf2-fntest's flat test bus (src/apps/cf2-fntest/), which holds a snapshot of
//     RAM and VRAM and reports any access outside ROM, RAM or VRAM.
#pragma once

#include "regs.h"

#include <cstdint>

namespace cf2::game {

class Bus {
public:
	virtual ~Bus() = default;
	virtual uint8_t read8(uint32_t addr) = 0;
	virtual void write8(uint32_t addr, uint8_t value) = 0;

	// Runs the ROM routine at `addr` as a call instruction would: `r` holds the
	// registers it gets (current bank, XIX/XIY/XIZ, F; XSP = the caller's stack
	// pointer, the return address is pushed below it) and is left as the routine
	// leaves them. This is how readable code uses ROM systems that have no
	// readable version yet (src/game/rom.h names each one). The recompiled
	// runtime runs the generated code (interrupts, timers and the cycle budget
	// carry on inside it); cf2-fntest runs the interpreter. Returns false if this
	// bus cannot run ROM code or the routine did not return normally.
	virtual bool call_rom(uint32_t addr, Regs &r)
	{
		(void)addr;
		(void)r;
		return false;
	}

	// The CPU is little-endian; multi-byte values are read byte by byte, as the
	// CPU core does, so a value may straddle any boundary.
	uint16_t read16(uint32_t a) { return uint16_t(read8(a) | (read8(a + 1) << 8)); }
	uint32_t read32(uint32_t a) { return uint32_t(read16(a)) | (uint32_t(read16(a + 2)) << 16); }
	void write16(uint32_t a, uint16_t v)
	{
		write8(a, uint8_t(v));
		write8(a + 1, uint8_t(v >> 8));
	}
	void write32(uint32_t a, uint32_t v)
	{
		write16(a, uint16_t(v));
		write16(a + 2, uint16_t(v >> 16));
	}

	// Time estimate: hand-written code is not cycle-exact. Each routine reports
	// roughly what the ROM routine would have cost (CPU states, 6.144 MHz), so the
	// game keeps about the same frame load. Only the total matters.
	void charge(int states) { m_states += states; }
	int charged() const { return m_states; }
	void reset_charge() { m_states = 0; }

private:
	int m_states = 0;
};

// A typed variable in emulated memory: `Ref<uint8_t> count{bus, 0x411C};`
// then `count = count + 1;` or `uint8_t n = count;`.
template <typename T>
class Ref {
	static_assert(sizeof(T) == 1 || sizeof(T) == 2 || sizeof(T) == 4, "8/16/32-bit values only");

public:
	Ref(Bus &bus, uint32_t addr) : m_bus(&bus), m_addr(addr) {}
	Ref(const Ref &) = default;
	T get() const
	{
		if constexpr (sizeof(T) == 1) return T(m_bus->read8(m_addr));
		else if constexpr (sizeof(T) == 2) return T(m_bus->read16(m_addr));
		else return T(m_bus->read32(m_addr));
	}
	void set(T v) const
	{
		if constexpr (sizeof(T) == 1) m_bus->write8(m_addr, uint8_t(v));
		else if constexpr (sizeof(T) == 2) m_bus->write16(m_addr, uint16_t(v));
		else m_bus->write32(m_addr, uint32_t(v));
	}
	operator T() const { return get(); }
	const Ref &operator=(T v) const
	{
		set(v);
		return *this;
	}
	Ref &operator=(const Ref &o)
	{
		set(o.get());
		return *this;
	}
	uint32_t addr() const { return m_addr; }

private:
	Bus *m_bus;
	uint32_t m_addr;
};

// A fixed-size array of T in emulated memory.
template <typename T>
class RefArray {
public:
	RefArray(Bus &bus, uint32_t addr) : m_bus(&bus), m_addr(addr) {}
	Ref<T> operator[](uint32_t i) const { return Ref<T>(*m_bus, m_addr + uint32_t(sizeof(T)) * i); }
	uint32_t addr() const { return m_addr; }

private:
	Bus *m_bus;
	uint32_t m_addr;
};

} // namespace cf2::game
