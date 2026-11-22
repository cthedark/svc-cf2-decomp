// SPDX-License-Identifier: MIT
#include "decode.h"

#include <cstring>

using A = tlcs900_access<2>;
using D = tlcs900_device;

HClass A::handler_class(ophandler h)
{
	if (h == &D::op_JR || h == &D::op_JRL) return HClass::JR;
	if (h == &D::op_JPI) return HClass::JPI;
	if (h == &D::op_JPM) return HClass::JPM;
	if (h == &D::op_CALLI) return HClass::CALLI;
	if (h == &D::op_CALR) return HClass::CALR;
	if (h == &D::op_CALLM) return HClass::CALLM;
	if (h == &D::op_DJNZB || h == &D::op_DJNZW) return HClass::DJNZ;
	if (h == &D::op_RET || h == &D::op_RETD || h == &D::op_RETI) return HClass::RET;
	if (h == &D::op_RETCC) return HClass::RETCC;
	if (h == &D::op_SWI || h == &D::op_SWI900) return HClass::SWI;
	if (h == &D::op_LDIR || h == &D::op_LDDR || h == &D::op_LDIRW || h == &D::op_LDDRW ||
	    h == &D::op_CPIR || h == &D::op_CPDR || h == &D::op_CPIRW || h == &D::op_CPDRW)
		return HClass::Repeat;
	if (h == &D::op_HALT) return HClass::HALT;
	if (h == &D::op_LDX) return HClass::LDX;
	if (h == &D::op_HLE) return HClass::HLE;
	if (h == &D::op_DB) return HClass::DB;
	if (h == &D::op_80 || h == &D::op_88 || h == &D::op_90 || h == &D::op_98 || h == &D::op_A0 ||
	    h == &D::op_A8 || h == &D::op_B0 || h == &D::op_B8 || h == &D::op_C0 || h == &D::oC8 ||
	    h == &D::op_D0 || h == &D::oD8 || h == &D::op_E0 || h == &D::op_E8 || h == &D::op_F0)
		return HClass::Prefix;
	return HClass::Other;
}

const char *A::handler_name(ophandler h)
{
	// handlers.inc is made by CMake from the op_* declarations in tlcs900.h.
#define X(name) if (h == &D::name) return #name;
#include "handlers.inc"
#undef X
	return nullptr;
}

A::table A::prefix_table(const Cpu &c, ophandler h)
{
	if (h == &D::op_80 || h == &D::op_88) return c.m_mnemonic_80;
	if (h == &D::op_90) return c.m_mnemonic_90;
	if (h == &D::op_98) return c.m_mnemonic_98;
	if (h == &D::op_A0 || h == &D::op_A8) return c.m_mnemonic_a0;
	if (h == &D::op_B0) return c.m_mnemonic_b0;
	if (h == &D::op_B8) return c.m_mnemonic_b8;
	if (h == &D::op_C0) return c.m_mnemonic_c0;
	if (h == &D::oC8) return c.m_mnemonic_c8;
	if (h == &D::op_D0) return c.m_mnemonic_d0;
	if (h == &D::oD8) return c.m_mnemonic_d8;
	if (h == &D::op_E0) return c.m_mnemonic_e0;
	if (h == &D::op_E8) return c.m_mnemonic_e8;
	if (h == &D::op_F0) return c.m_mnemonic_f0;
	return nullptr;
}

A::ophandler A::final_handler(const Cpu &c, uint32_t pc, uint8_t (*rd)(void *, uint32_t), void *ctx)
{
	const uint8_t p = rd(ctx, pc);
	const inst &first = (*c.m_mnemonic)[p];
	const ophandler h = first.opfunc;
	table t = prefix_table(c, h);
	if (!t)
		return h;
	// Bytes the prefix handler reads before execute_op() reads the second opcode
	// (mirrors op_80 ... op_F0 in 900tbl.hxx).
	uint32_t n = 1;
	if (h == &D::op_88 || h == &D::op_98 || h == &D::op_A8 || h == &D::op_B8) {
		n = 2;
	} else if (h == &D::op_C0 || h == &D::op_D0 || h == &D::op_E0 || h == &D::op_F0) {
		switch (p & 7) {
		case 0: n = 2; break;
		case 1: n = 3; break;
		case 2: n = 4; break;
		case 3: {
			const uint8_t m = rd(ctx, pc + 1);
			switch (m & 3) {
			case 0: n = 2; break;
			case 1: n = 4; break;
			case 2: n = 2; break;
			default: n = (m == 0x03 || m == 0x07 || m == 0x13) ? 4 : 2; break;
			}
			break;
		}
		default: n = 2; break;  // 4 = (-xrr), 5 = (xrr+)
		}
	} else if (h == &D::oC8 || h == &D::oD8 || h == &D::op_E8) {
		n = BIT(p, 3) ? 1 : 2;
	}
	return (*t)[rd(ctx, pc + n)].opfunc;
}
