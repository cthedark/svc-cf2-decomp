// SPDX-License-Identifier: MIT
// Opcode-table walking shared by the recompiler (cf2-recomp) and its runtime.
// Everything here reads the interpreter's own tables through a CPU instance, so
// the recompiler decodes exactly what execute_op() would execute.
#pragma once

#include "tmp95c061.h"

#include <cstdint>

// Handler kinds that matter for control flow.
enum class HClass : uint8_t {
	Other,      // PC is left at the end of the instruction
	JR,         // JR cc,d8 / JRL cc,d16 (target in ea2)
	JPI,        // JP imm16/imm24 (target in imm1)
	JPM,        // JP cc,mem (target in ea2)
	CALLI,      // CALL imm (target in imm1)
	CALR,       // CALR d16 (target in ea1)
	CALLM,      // CALL cc,mem (target in ea2)
	DJNZ,       // DJNZ r,d8 (target in ea2)
	RET,        // RET, RETD, RETI: always return
	RETCC,      // RET cc
	SWI,        // SWI n: pushes PC+SR and enters the BIOS
	Repeat,     // LDIR/LDDR/CPIR/CPDR (+W): PC -= 2 while repeating
	HALT,
	LDX,        // reads its own 5 operand bytes inside the handler
	HLE,        // opcode 0x1F (HLE BIOS stubs): may set any PC
	DB,         // undefined opcode: logs, PC left after the bytes consumed
	Prefix,     // a first-level handler that reads a second opcode (op_80 ... op_F0)
};

template <>
struct tlcs900_access<2> {
	using Cpu = tmp95c061_device;
	using ophandler = tlcs900_device::ophandler;
	using inst = tlcs900_device::tlcs900inst;
	using table = const inst (*)[256];

	static HClass handler_class(ophandler h);
	static const char *handler_name(ophandler h);  // e.g. "op_LDWMR"; nullptr if unknown

	// The second-level table a prefix handler continues in (nullptr if `h` is not a prefix).
	static table prefix_table(const Cpu &c, ophandler h);

	// Walks the tables for the instruction at `pc` and returns the final handler
	// (the one execute_op() calls last), reading code bytes with `rd(ctx, addr)`.
	// Used by the runtime's interpreter fallback to know calls from returns.
	static ophandler final_handler(const Cpu &c, uint32_t pc, uint8_t (*rd)(void *, uint32_t), void *ctx);
};
