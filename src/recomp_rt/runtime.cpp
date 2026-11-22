// SPDX-License-Identifier: MIT
// Runtime glue for recompiled code: dispatch, calls and returns, interrupts,
// interpreter fallback and the fiber the recompiled CPU runs on.
#include "rt.h"

#include "decode.h"
#include "fiber.h"
#include "override.h"

#include <algorithm>
#include <cstdio>

using R = tlcs900_access<0>;
using Cpu = cf2rt::Cpu;
using cf2rt::Fn;
using cf2rt::Runtime;

namespace {

uint32_t crc32_update(uint32_t crc, uint8_t b)
{
	crc ^= b;
	for (int k = 0; k < 8; ++k)
		crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
	return crc;
}

uint8_t read_code(void *ctx, uint32_t a) { return static_cast<Cpu *>(ctx)->read_byte(a & 0xffffff); }

// One interpreter step, exactly the body of tlcs900_device::run()'s loop, plus
// what the caller needs to keep frames paired: +1 when an interrupt was
// accepted, +1 for a call taken, -1 for a return taken.
struct StepResult {
	int delta = 0;
	bool call = false;  // an interpreted call was taken
};

} // namespace

template <>
struct tlcs900_access<4> {
	static int &icount(Cpu &c) { return c.m_icount; }
	static uint32_t pc(Cpu &c) { return c.m_pc.d; }
	static void clear_prefetch(Cpu &c) { c.m_prefetch_clear = true; }

	static StepResult step(Cpu &c, Runtime &r)
	{
		StepResult res;
		if (r.m_step_open) {
			r.m_step_open = false;
		} else {
			c.m_cycles = 0;
			if (c.m_check_irqs) {
				if (c.m_irq_inhibit) {
					c.m_irq_inhibit = false;
				} else {
					const uint32_t sp = c.m_xssp.d, pc = c.m_pc.d;
					c.tmp95c061_device::tlcs900_check_irqs();
					c.m_check_irqs = 0;
					if (c.m_xssp.d != sp || c.m_pc.d != pc) {
						res.delta = 1;
						++r.m_stats.irqs;
					}
				}
			} else {
				c.m_irq_inhibit = false;
			}
		}

		if (c.m_halted) {
			c.m_cycles += 8;
			++r.m_stats.interp_halted;
		} else {
			c.m_insn_pc = c.m_pc.d;
			if (c.trace_hook)
				c.trace_hook(c.trace_ctx);
			const HClass k = tlcs900_access<2>::handler_class(
			    tlcs900_access<2>::final_handler(c, c.m_pc.d, read_code, &c));
			const uint32_t sp = c.m_xssp.d;
			++r.m_stats.interp;
			if (r.record_fallback_pcs)
				++r.m_fallback_pcs[c.m_pc.d];
			c.execute_op(*c.m_mnemonic);
			switch (k) {
			case HClass::CALLI:
			case HClass::CALR:
			case HClass::CALLM:
			case HClass::SWI:
				if (c.m_xssp.d < sp) {
					++res.delta;
					res.call = true;
				}
				break;
			case HClass::RET:
				--res.delta;
				break;
			case HClass::RETCC:
				if (c.m_xssp.d != sp)
					--res.delta;
				break;
			default:
				break;
			}
		}

		c.tmp95c061_device::tlcs900_handle_ad();
		c.tmp95c061_device::tlcs900_handle_timers();
		c.tmp95c061_device::tlcs900_check_hdma();
		c.m_icount -= c.m_cycles;
		if (c.m_icount <= 0)
			R::yield(c);
		return res;
	}

	// Interprets until `depth` frames have returned. Generated code takes over
	// whenever the PC reaches an instruction it has (then that call counts as one
	// frame returning when it comes back).
	static void run_frames(Cpu &c, Runtime &r, int depth)
	{
		++r.m_stats.fallback_entries;
		// The prefetch queue is only meaningful for straight-line interpretation;
		// every way into the interpreter follows a control transfer that already
		// cleared it, so this is a no-op kept as a guarantee (see notes).
		c.m_prefetch_clear = true;
		bool fresh = true;  // next interpreted instruction was reached by a control transfer
		for (;;) {
			if (!c.m_halted) {
				if (Fn f = r.lookup(c.m_pc.d)) {
					R::invoke(c, f, c.m_pc.d);
					c.m_prefetch_clear = true;
					fresh = false;  // resuming after a return, not a new entry
					if (--depth <= 0)
						return;
					continue;
				}
				// ROM code with no generated routine: candidates for the function list
				if (fresh && r.record_fallback_pcs && c.m_pc.d >= 0x200000 && c.m_pc.d < 0x400000)
					++r.m_rom_fallback_entries[c.m_pc.d];
			}
			const bool from_rom = c.m_pc.d >= 0x200000 && c.m_pc.d < 0x400000;
			const StepResult sr = step(c, r);
			depth += sr.delta;
			// a call, or a jump from BIOS/RAM code (e.g. an interrupt vector stub) into ROM
			fresh = sr.call || !from_rom;
			if (depth <= 0)
				return;
		}
	}
};

template <>
struct tlcs900_access<5> {
	static void fields(Cpu &c, std::vector<cf2rt::Field> &out)
	{
		out.clear();
		auto add = [&](const std::string &n, uint64_t v) { out.push_back({ n, v }); };
		auto arr = [&](const char *n, const auto *p, int count) {
			for (int i = 0; i < count; ++i)
				add(std::string(n) + "[" + std::to_string(i) + "]", uint64_t(p[i]));
		};
		static const char *const bank_names[4] = { "xwa", "xbc", "xde", "xhl" };
		const PAIR *banks[4] = { c.m_xwa, c.m_xbc, c.m_xde, c.m_xhl };
		for (int r = 0; r < 4; ++r)
			for (int b = 0; b < 4; ++b)
				add(std::string(bank_names[r]) + std::to_string(b), banks[r][b].d);
		add("xix", c.m_xix.d);
		add("xiy", c.m_xiy.d);
		add("xiz", c.m_xiz.d);
		add("xssp", c.m_xssp.d);
		add("xnsp", c.m_xnsp.d);
		add("pc", c.m_pc.d);
		add("sr", c.m_sr.d);
		add("f2", c.m_f2.d);
		for (int i = 0; i < 4; ++i) {
			add("dmas" + std::to_string(i), c.m_dmas[i].d);
			add("dmad" + std::to_string(i), c.m_dmad[i].d);
			add("dmac" + std::to_string(i), c.m_dmac[i].d);
			add("dmam" + std::to_string(i), c.m_dmam[i].d);
		}
		add("intnest", c.m_intnest);
		add("timer_pre", c.m_timer_pre);
		arr("timer_8", c.m_timer_8, 6);
		arr("timer_change", c.m_timer_change, 8);
		add("irq_inhibit", c.m_irq_inhibit);
		arr("level", c.m_level, TLCS900_NUM_INPUTS);
		add("check_irqs", uint64_t(c.m_check_irqs));
		add("ad_cycles_left", uint64_t(c.m_ad_cycles_left));
		add("nmi_state", uint64_t(c.m_nmi_state));
		add("halted", uint64_t(c.m_halted));
		add("icount", uint64_t(int64_t(c.m_icount)));
		add("regbank", uint64_t(c.m_regbank));
		add("cycles", uint64_t(int64_t(c.m_cycles)));
		add("insn_pc", c.m_insn_pc);
		// operand state of the last instruction (identical by construction)
		add("op", c.m_op);
		add("ea1", c.m_ea1.d);
		add("ea2", c.m_ea2.d);
		add("imm1", c.m_imm1.d);
		add("imm2", c.m_imm2.d);
		add("reg1", c.m_reg1);
		add("reg2", c.m_reg2);
		// TMP95C061 peripherals
		arr("port_latch", c.m_port_latch, Cpu::NUM_PORTS);
		arr("port_control", c.m_port_control, Cpu::NUM_PORTS);
		arr("port_function", c.m_port_function, Cpu::NUM_PORTS);
		add("trun", c.m_trun);
		arr("t8_reg", c.m_t8_reg, 4);
		arr("t8_mode", c.m_t8_mode, 2);
		add("t8_invert", c.m_t8_invert);
		add("trdc", c.m_trdc);
		add("to1", c.m_to1);
		add("to3", c.m_to3);
		arr("t16_reg", c.m_t16_reg, 4);
		arr("t16_cap", c.m_t16_cap, 4);
		arr("t16_mode", c.m_t16_mode, 2);
		arr("t16_invert", c.m_t16_invert, 2);
		add("t45cr", c.m_t45cr);
		arr("pgreg", c.m_pgreg, 2);
		add("pg01cr", c.m_pg01cr);
		add("watchdog_mode", c.m_watchdog_mode);
		arr("sc_buf", c.m_sc_buf, 2);
		arr("sc_cr", c.m_sc_cr, 2);
		arr("sc_mod", c.m_sc_mod, 2);
		arr("br_cr", c.m_br_cr, 2);
		add("od_enable", c.m_od_enable);
		arr("ad_result", c.m_ad_result, 4);
		add("ad_mode", c.m_ad_mode);
		arr("int_reg", c.m_int_reg, 0xb);
		add("iimc", c.m_iimc);
		arr("dma_vector", c.m_dma_vector, 4);
		arr("block_cs", c.m_block_cs, 4);
		add("external_cs", c.m_external_cs);
		arr("mem_start_reg", c.m_mem_start_reg, 4);
		arr("mem_start_mask", c.m_mem_start_mask, 4);
		add("dram_refresh", c.m_dram_refresh);
		add("dram_access", c.m_dram_access);
	}
};

void cf2rt::cpu_fields(Cpu &c, std::vector<Field> &out) { tlcs900_access<5>::fields(c, out); }

using I = tlcs900_access<4>;

bool R::accept_irq(Cpu &c)
{
	const uint32_t sp = c.m_xssp.d, pc = c.m_pc.d;
	c.tmp95c061_device::tlcs900_check_irqs();
	c.m_check_irqs = 0;
	if (c.m_xssp.d == sp && c.m_pc.d == pc)
		return false;
	// Taken: the handler's first instruction belongs to this same step, so the
	// next begin()/step() must not start a new one.
	Runtime &r = rt(c);
	++r.m_stats.irqs;
	r.m_step_open = true;
	if (++r.m_depth > r.max_depth)
		unwind(c);
	run_at(c, c.m_pc.d);
	--r.m_depth;
	return true;
}

void R::call(Cpu &c)
{
	Runtime &r = rt(c);
	if (++r.m_depth > r.max_depth)
		unwind(c);
	++r.m_stats.calls;
	run_at(c, c.m_pc.d);
	--r.m_depth;
}

void R::run_at(Cpu &c, uint32_t pc)
{
	Runtime &r = rt(c);
	if (!c.m_halted) {
		if (Fn f = r.lookup(pc)) {
#if defined(CF2_TRAMPOLINE)
			return invoke(c, f, pc);
#else
			CF2_MUSTTAIL return f(c, pc);
#endif
		}
	}
	I::run_frames(c, r, 1);
}

void R::halt_wait(Cpu &c)
{
	Runtime &r = rt(c);
	while (c.m_halted) {
		const int d = I::step(c, r).delta;
		if (d > 0)
			I::run_frames(c, r, d);
	}
}

void R::yield(Cpu &c) { rt(c).m_fiber->switch_out(); }

void R::unwind(Cpu &c)
{
	++rt(c).m_stats.unwinds;
	throw cf2rt::Unwind{};
}

namespace cf2rt {

Runtime::Runtime(const GenTable &table) : m_table(table)
{
	m_lo = table.code_lo;
	m_span = table.code_hi > table.code_lo ? table.code_hi - table.code_lo : 0;
	m_index.assign(m_span, -1);
	m_fns.resize(table.function_count);
	for (uint32_t i = 0; i < table.function_count; ++i)
		m_fns[i] = table.functions[i].fn;
	for (uint32_t i = 0; i < table.entry_count; ++i) {
		const GenEntry &e = table.entries[i];
		if (e.addr - m_lo < m_span)
			m_index[e.addr - m_lo] = int32_t(e.fn_index);
	}
}

Runtime::~Runtime() { detach(); }

bool Runtime::attach(Cpu &cpu, std::string *err)
{
	detach();
	uint32_t crc = 0xffffffffu;
	for (uint32_t a = m_table.code_lo; a < m_table.code_hi; ++a)
		crc = crc32_update(crc, cpu.read_byte(a));
	crc ^= 0xffffffffu;
	if (crc != m_table.code_crc32) {
		if (err) {
			char buf[160];
			std::snprintf(buf, sizeof(buf),
			              "generated code does not match this ROM (code CRC-32 %08X, generated from %08X); rebuild with "
			              "-DCF2_ROM pointing at this ROM",
			              crc, m_table.code_crc32);
			*err = buf;
		}
		return false;
	}
	// Phase 5: readable game routines named by CF2_GAME (override.h); off by default
	if (m_ov.empty() && !use_game_code_from_env(*this, err))
		return false;
	m_cpu = &cpu;
	m_step_open = false;
	m_depth = 0;
	m_fiber = std::make_unique<Fiber>(size_t(64) << 20, &Runtime::fiber_main, this);
	cpu.run_hook = &Runtime::run_hook;
	cpu.run_hook_ctx = this;
	return true;
}

void Runtime::detach()
{
	if (m_cpu) {
		m_cpu->run_hook = nullptr;
		m_cpu->run_hook_ctx = nullptr;
		// The CPU is left between two steps (the fiber is only ever suspended in
		// end()), so the interpreter can carry on from here.
		I::clear_prefetch(*m_cpu);
	}
	m_fiber.reset();
	m_cpu = nullptr;
}

int Runtime::run_hook(void *ctx, int cycles)
{
	auto *r = static_cast<Runtime *>(ctx);
	I::icount(*r->m_cpu) = cycles;
	r->m_fiber->switch_in();
	return cycles - I::icount(*r->m_cpu);
}

void Runtime::fiber_main(void *ctx)
{
	auto *r = static_cast<Runtime *>(ctx);
	Cpu &c = *r->m_cpu;
	for (;;) {
		try {
			r->m_depth = 0;
			r->m_tail_fn = nullptr;
			R::run_at(c, I::pc(c));
		} catch (const Unwind &) {
			// The C++ stack was only a cache of the emulated one; carry on from the PC.
		}
	}
}

std::vector<std::pair<uint32_t, uint64_t>> Runtime::fallback_pcs(size_t max) const
{
	std::vector<std::pair<uint32_t, uint64_t>> v(m_fallback_pcs.begin(), m_fallback_pcs.end());
	std::sort(v.begin(), v.end(), [](const auto &a, const auto &b) {
		return a.second != b.second ? a.second > b.second : a.first < b.first;
	});
	if (v.size() > max)
		v.resize(max);
	return v;
}

} // namespace cf2rt
