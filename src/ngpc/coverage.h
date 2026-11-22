// SPDX-License-Identifier: MIT
// Run-time code coverage: every executed instruction start and every control
// transfer target (call, jump, interrupt handler), deduplicated.
//
// The recorder is fed one instruction start at a time (pc and stack pointer,
// before the instruction runs). It never looks at CPU internals: it compares
// each pc with the previous instruction's fall-through address, and a decoder
// callback says how long that instruction was and whether it was a call, jump,
// return or SWI. A transfer that the previous instruction cannot explain is an
// interrupt; its context is kept until the matching RETI so that a call or jump
// interrupted right after it is still classified correctly.
//
// Each instruction is also attributed to the function it ran in: a shadow call
// stack, popped when the stack pointer climbs back above a frame's entry value,
// gives the call (or interrupt handler) target that owns it.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace ngpc {

class Coverage {
public:
	enum Kind : uint8_t {
		K_OTHER = 0,
		K_CALL,         // call/calr with an address operand
		K_CALL_X,       // call through a register or memory
		K_JUMP,         // jp/jr/jrl/djnz with an address operand
		K_JUMP_X,       // jp through a register or memory
		K_RET,          // ret/retd
		K_RETI,
		K_SWI,
	};
	struct Decoded {
		uint8_t len = 1;
		Kind kind = K_OTHER;
	};
	// Classifies one line of MAME tlcs900 disassembly ("call NZ,0x20ac46").
	static Kind classify(const std::string &text);

	using Decoder = std::function<Decoded(uint32_t pc)>;
	explicit Coverage(Decoder d) : m_decode(std::move(d)) {}

	// HLE BIOS stub layout (hle_bios.cpp): entering [entry_lo, entry_hi) means an
	// interrupt or SWI; an instruction in [vector_lo, vector_hi) jumps to a user
	// interrupt handler.
	uint32_t entry_lo = 0xff1200, entry_hi = 0xff1600;
	uint32_t vector_lo = 0xff1300, vector_hi = 0xff1348;
	uint32_t root = 0;  // owner for code that runs with an empty shadow stack (the entry point)

	void step(uint32_t pc, uint32_t sp, uint64_t frame);

	enum TargetKind : uint8_t { T_CALL = 1, T_CALL_X = 2, T_JUMP = 4, T_JUMP_X = 8, T_VECTOR = 16 };
	struct Target {
		uint8_t kinds = 0;      // TargetKind bits
		uint64_t first_frame = 0;
		uint64_t count = 0;
		uint32_t first_from = 0;  // pc of the first instruction that reached it
	};
	struct Insn {
		uint32_t owner = 0;  // first function this instruction was seen in
		uint8_t len = 0;
		uint64_t first_frame = 0;
	};
	const std::map<uint32_t, Target> &targets() const { return m_targets; }
	const std::map<uint32_t, Insn> &insns() const { return m_insns; }
	uint64_t unexplained() const { return m_unexplained; }  // transfers no rule explained

	// Writes the text format read by tools/coverage_diff.py.
	bool write(const std::string &path, const std::string &header) const;

private:
	struct Ctx { uint32_t pc; Decoded d; };
	struct Frame { uint32_t owner; uint32_t sp; };
	Decoder m_decode;
	std::unordered_map<uint32_t, Decoded> m_cache;  // ROM/BIOS only; RAM is decoded each time
	bool m_have_prev = false;
	Ctx m_prev{};
	std::vector<Ctx> m_irq;       // contexts interrupted by an IRQ/SWI, until RETI
	std::vector<Frame> m_frames;  // shadow call stack
	std::map<uint32_t, Target> m_targets;
	std::map<uint32_t, Insn> m_insns;
	uint64_t m_unexplained = 0;
	std::map<std::pair<uint32_t, uint32_t>, uint64_t> m_unexplained_pairs;  // (from, to) -> count

	Decoded decode(uint32_t pc);
	void add_target(uint32_t pc, uint8_t kind, uint32_t from, uint64_t frame);
	void transfer(const Ctx &from, uint32_t pc, uint32_t sp, uint64_t frame);
};

} // namespace ngpc
