// license:BSD-3-Clause
// copyright-holders:Wilbert Pol
/*******************************************************************

Toshiba TLCS-900 emulation

Adapted for cvs-cf2-decomp from MAME src/devices/cpu/tlcs900/tlcs900.cpp
(mamedev/mame commit 6f9a2f023e1a951ba34f289d6a4d214a9578676b).
Changes: MAME device plumbing (save states, debugger state, disassembler,
address spaces) removed; execute_run() becomes run(cycles); opcode 0x1F
dispatches to hle_hook() for the NGPC HLE BIOS. For the static recompiler
(phase 4): run() returns run_hook() when one is installed, and the ALU/shift
helper templates are explicitly instantiated. Instruction semantics are
unchanged.

TODO:
- implement the remaining internal mcu features (serial transfer, etc)
- add support for 900 minimum and normal modes

*******************************************************************/

#include "tlcs900.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <iterator>
#include <type_traits>

namespace tlcs900_compat {
static log_sink g_sink = nullptr;
static void *g_ctx = nullptr;

void set_log_sink(log_sink sink, void *ctx)
{
	g_sink = sink;
	g_ctx = ctx;
}

void vlog(const char *fmt, va_list ap)
{
	char buf[512];
	std::vsnprintf(buf, sizeof(buf), fmt, ap);
	if (g_sink)
		g_sink(g_ctx, buf);
	else
		std::fputs(buf, stderr);
}
} // namespace tlcs900_compat


tlcs900_device::tlcs900_device() :
	m_am8_16(0),
	m_mnemonic_80(&s_mnemonic_80),
	m_mnemonic_88(&s_mnemonic_88),
	m_mnemonic_90(&s_mnemonic_90),
	m_mnemonic_98(&s_mnemonic_98),
	m_mnemonic_a0(&s_mnemonic_a0),
	m_mnemonic_b0(&s_mnemonic_b0),
	m_mnemonic_b8(&s_mnemonic_b8),
	m_mnemonic_c0(&s_mnemonic_c0),
	m_mnemonic_c8(&s_mnemonic_c8),
	m_mnemonic_d0(&s_mnemonic_d0),
	m_mnemonic_d8(&s_mnemonic_d8),
	m_mnemonic_e0(&s_mnemonic_e0),
	m_mnemonic_e8(&s_mnemonic_e8),
	m_mnemonic_f0(&s_mnemonic_f0),
	m_mnemonic(&s_mnemonic)
{
}

tlcs900h_device::tlcs900h_device() :
	tlcs900_device()
{
	m_mnemonic_80 = &s_mnemonic_80;
	m_mnemonic_88 = &s_mnemonic_88;
	m_mnemonic_90 = &s_mnemonic_90;
	m_mnemonic_98 = &s_mnemonic_98;
	m_mnemonic_a0 = &s_mnemonic_a0;
	m_mnemonic_b0 = &s_mnemonic_b0;
	m_mnemonic_b8 = &s_mnemonic_b8;
	m_mnemonic_c0 = &s_mnemonic_c0;
	m_mnemonic_c8 = &s_mnemonic_c8;
	m_mnemonic_d0 = &s_mnemonic_d0;
	m_mnemonic_d8 = &s_mnemonic_d8;
	m_mnemonic_e0 = &s_mnemonic_e0;
	m_mnemonic_e8 = &s_mnemonic_e8;
	m_mnemonic_f0 = &s_mnemonic_f0;
	m_mnemonic = &s_mnemonic;
}


static constexpr u8 FLAG_CF = 0x01;
static constexpr u8 FLAG_NF = 0x02;
static constexpr u8 FLAG_VF = 0x04;
static constexpr u8 FLAG_HF = 0x10;
static constexpr u8 FLAG_ZF = 0x40;
static constexpr u8 FLAG_SF = 0x80;


inline uint8_t tlcs900_device::RDOP()
{
	uint8_t data;

	if (m_prefetch_clear)
	{
		for (int i = 0; i < 4; i++)
		{
			m_prefetch[i] = RDMEM(m_pc.d + i);
		}
		m_prefetch_index = 0;
		m_prefetch_clear = false;
	}
	else
	{
		m_prefetch[m_prefetch_index] = RDMEM(m_pc.d + 3);
		m_prefetch_index = (m_prefetch_index + 1) & 0x03;
	}
	data = m_prefetch[m_prefetch_index];
	m_pc.d++;
	return data;
}


void tlcs900_device::device_start()
{
	m_pc.d = 0;
	std::fill(std::begin(m_xwa), std::end(m_xwa), PAIR{});
	std::fill(std::begin(m_xbc), std::end(m_xbc), PAIR{});
	std::fill(std::begin(m_xde), std::end(m_xde), PAIR{});
	std::fill(std::begin(m_xhl), std::end(m_xhl), PAIR{});
	m_xix.d = 0;
	m_xiy.d = 0;
	m_xiz.d = 0;
	m_xnsp.d = 0;
	m_xssp.d = 0;
	m_sr.d = 0;
	m_f2.d = 0;
	std::fill(std::begin(m_dmas), std::end(m_dmas), PAIR{});
	std::fill(std::begin(m_dmad), std::end(m_dmad), PAIR{});
	std::fill(std::begin(m_dmac), std::end(m_dmac), PAIR{});
	std::fill(std::begin(m_dmam), std::end(m_dmam), PAIR{});
	m_intnest = 0;
	m_reg1 = regsel_dummy;
	m_reg2 = regsel_dummy;
	m_timer_pre = 0;
	std::fill(std::begin(m_timer_8), std::end(m_timer_8), 0);
	std::fill(std::begin(m_timer_change), std::end(m_timer_change), 0);
	std::fill(std::begin(m_level), std::end(m_level), CLEAR_LINE);
	m_check_irqs = 0;
	m_ad_cycles_left = 0;
	m_nmi_state = CLEAR_LINE;
	m_prefetch_clear = true;
	m_irq_inhibit = false;
	m_prefetch_index = 0;
	std::fill(std::begin(m_prefetch), std::end(m_prefetch), 0);
	m_halted = 0;
	m_regbank = 0;
	m_icount = 0;
	m_cycles = 0;
	m_op = 0;
}

void tlcs900_device::device_reset()
{
	m_pc.d = 0x00008000;
	/* system mode, iff set to 111, min mode, register bank 0 */
	m_sr.d = 0xf000;
	m_regbank = 0;
	m_xssp.d = 0x0100;
	m_intnest = 0;   /* no interrupt is in progress out of reset */
	m_halted = 0;
	m_check_irqs = 0;
	m_prefetch_clear = true;
	m_irq_inhibit = false;
}

void tlcs900h_device::device_reset()
{
	m_pc.b.l = RDMEM(0xff'ff00);
	m_pc.b.h = RDMEM(0xff'ff01);
	m_pc.b.h2 = RDMEM(0xff'ff02);
	m_pc.b.h3 = 0;
	/* system mode, iff set to 111, max mode, register bank 0 */
	m_sr.d = 0xf800;
	m_regbank = 0;
	m_xssp.d = 0x0100;
	m_intnest = 0;   /* no interrupt is in progress out of reset */
	m_halted = 0;
	m_check_irqs = 0;
	m_prefetch_clear = true;
	m_irq_inhibit = false;
}


#include "900tbl.hxx"
#include "900htbl.hxx"

/* cvs-cf2-decomp: the recompiler's --readable output inlines handler bodies,
   which call these helpers; instantiate them here so they can be linked. */
#define CF2_INST3(decl) decl(uint8_t) decl(uint16_t) decl(uint32_t)
#define CF2_BIN(T) template T tlcs900_device::adc<T>(T, T); template T tlcs900_device::add<T>(T, T); \
	template T tlcs900_device::sbc<T>(T, T); template T tlcs900_device::sub<T>(T, T); \
	template T tlcs900_device::and_<T>(T, T); template T tlcs900_device::or_<T>(T, T); \
	template T tlcs900_device::xor_<T>(T, T); template void tlcs900_device::parity<T>(T);
#define CF2_SHIFT(T) template T tlcs900_device::rl<T>(T, uint8_t); template T tlcs900_device::rlc<T>(T, uint8_t); \
	template T tlcs900_device::rr<T>(T, uint8_t); template T tlcs900_device::rrc<T>(T, uint8_t); \
	template T tlcs900_device::sla<T>(T, uint8_t); template T tlcs900_device::sra<T>(T, uint8_t); \
	template T tlcs900_device::srl<T>(T, uint8_t);
#define CF2_CF(T) template void tlcs900_device::ldcf<T>(uint8_t, T); template void tlcs900_device::andcf<T>(uint8_t, T); \
	template void tlcs900_device::orcf<T>(uint8_t, T); template void tlcs900_device::xorcf<T>(uint8_t, T);
CF2_INST3(CF2_BIN)
CF2_INST3(CF2_SHIFT)
CF2_CF(uint8_t)
CF2_CF(uint16_t)
#undef CF2_INST3
#undef CF2_BIN
#undef CF2_SHIFT
#undef CF2_CF


void tlcs900_device::op_HLE()
{
	/* cvs-cf2-decomp: opcode 0x1F is undefined on the TLCS-900/H. The HLE BIOS
	   places it in its stubs; anything else reaching it is an illegal opcode. */
	if (!hle_hook())
		logerror("%08x: invalid or illegal instruction 1f\n", m_insn_pc);
}


int tlcs900_device::run(int cycles)
{
	/* cvs-cf2-decomp: recompiled code runs the same steps elsewhere */
	if (run_hook)
		return run_hook(run_hook_ctx, cycles);

	m_icount = cycles;
	do
	{
		m_cycles = 0;

		if (m_check_irqs)
		{
			if (m_irq_inhibit)
			{
				/* Interrupt shadow after EI/RETI: on real TLCS-900 hardware,
				   interrupt acceptance is deferred until after the next instruction
				   following EI or RETI. This prevents immediate re-dispatch of
				   level-triggered interrupts before the return address instruction
				   gets a chance to execute (e.g. the EI 0; NOP; EI 6 pattern). */
				m_irq_inhibit = false;
			}
			else
			{
				tlcs900_check_irqs();
				m_check_irqs = 0;
			}
		}
		else
		{
			m_irq_inhibit = false;
		}

		if (m_halted)
		{
			m_cycles += 8;
		}
		else
		{
			m_insn_pc = m_pc.d;
			if (trace_hook)
				trace_hook(trace_ctx);
			execute_op(*m_mnemonic);
		}

		tlcs900_handle_ad();

		tlcs900_handle_timers();

		tlcs900_check_hdma();

		m_icount -= m_cycles;
	} while (m_icount > 0);
	return cycles - m_icount;
}
