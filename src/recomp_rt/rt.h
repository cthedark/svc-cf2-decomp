// SPDX-License-Identifier: MIT
// Runtime for recompiled TLCS-900/H code (cvs-cf2-decomp, phase 4).
//
// Generated functions (tlcs900_access<1>, written by cf2-recomp at build time) run
// one instruction at a time exactly as the interpreter's run() loop does:
//   begin()  - the start of a step: interrupt check (and entry into a handler)
//   ...      - the interpreter's operand setup, then the same handler
//   end()    - A/D, timers, micro-DMA, cycle budget; yields to the machine when
//              the slice is used up
// Control flow is decided by the PC each handler leaves, never by assumption:
// generated code only continues at a label when the PC equals that label's address.
//
// The recompiled CPU runs on its own fiber (stack), so a slice can end in the
// middle of any routine: the machine calls cpu.run(n) as before, the run hook
// switches to the fiber, and end() switches back when the budget is spent.
// See docs/notes-recomp.md.
#pragma once

#include "tmp95c061.h"

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// Tail jumps between routines (generated code writes CF2_TAIL(fn, pc); inside a
// tlcs900_access<1> member, `c` the CPU). With a guaranteed tail call (clang,
// GCC 15+) it is `return fn(c, pc)` reusing the frame. Without one (MSVC, GCC
// <= 14) a chain of jumps would grow the C++ stack, so it becomes a trampoline:
// the jump is recorded in the Runtime and the function returns; whoever called
// the routine (R::invoke) runs it next. Same order of execution, bounded stack.
// -DCF2_FORCE_TRAMPOLINE=1 selects the trampoline on any compiler (CMake
// CF2_TAIL_CALLS=TRAMPOLINE); CF2_TAIL_CALLS=MUSTTAIL makes its absence an error.
#if defined(__has_cpp_attribute) && !defined(CF2_FORCE_TRAMPOLINE)
#if __has_cpp_attribute(clang::musttail)
#define CF2_MUSTTAIL [[clang::musttail]]
#elif __has_cpp_attribute(gnu::musttail)
#define CF2_MUSTTAIL [[gnu::musttail]]
#endif
#endif
#ifndef CF2_MUSTTAIL
#if defined(CF2_REQUIRE_MUSTTAIL)
#error "CF2_TAIL_CALLS=MUSTTAIL: this compiler has no [[clang::musttail]] / [[gnu::musttail]]"
#endif
#define CF2_MUSTTAIL
#define CF2_NO_MUSTTAIL 1
#define CF2_TRAMPOLINE 1
#define CF2_TAIL(fn, pc) return R::tail(c, &fn, pc)
#else
#define CF2_TAIL(fn, pc) CF2_MUSTTAIL return fn(c, pc)
#endif

#if defined(__GNUC__)
#define CF2_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define CF2_UNLIKELY(x) (x)
#endif

namespace cf2rt {

using Cpu = tmp95c061_device;
// A recompiled routine. `entry` is the address to start at: the routine's own
// entry point, or any other instruction it contains (mid-routine entry).
using Fn = void (*)(Cpu &, uint32_t entry);

struct GenFunction {
	uint32_t addr;
	Fn fn;
};
// Every instruction start the generator decoded, with the routine that owns it.
struct GenEntry {
	uint32_t addr;
	uint32_t fn_index;
};
struct GenTable {
	const GenFunction *functions;
	uint32_t function_count;
	const GenEntry *entries;
	uint32_t entry_count;
	uint32_t code_lo, code_hi;  // ROM range covered by entries
	uint32_t code_crc32;        // CRC-32 of the ROM bytes code_lo..code_hi-1
	bool readable;              // generated with --readable
};

struct Stats {
	uint64_t native = 0;          // instructions executed by generated code
	uint64_t interp = 0;          // instructions executed by the interpreter fallback
	uint64_t interp_halted = 0;   // halted interpreter steps (no instruction)
	uint64_t irqs = 0;            // interrupts taken
	uint64_t calls = 0;           // calls made by generated code
	uint64_t unwinds = 0;         // C++ stack unwinds to the trampoline (depth limit)
	uint64_t fallback_entries = 0;// times the interpreter took over
	uint64_t block_entries = 0;   // --readable: fast blocks run (batched steps)
	uint64_t block_insns = 0;     // --readable: instructions run inside fast blocks
	uint64_t override_calls = 0;  // hand-written routines run instead of generated code
	uint64_t override_states = 0; // CPU states they charged
};

// Phase 5: a hand-written replacement for the ROM routine at `addr` (see
// override.h). `run` does the routine's work on the CPU state, from its first
// instruction up to (not including) its final RET, and returns the CPU states to
// charge. The runtime does the entry step's interrupt check, `run`, the RET, and
// then lets the charged time pass. Whenever control reaches `addr` (call, jump,
// tail jump or dispatch), the override runs instead of the generated code.
struct Override {
	uint32_t addr;
	const char *name;
	int (*run)(Cpu &c, const void *data);
	const void *data;
};

class Fiber;

class Runtime {
public:
	explicit Runtime(const GenTable &table);
	~Runtime();
	Runtime(const Runtime &) = delete;
	Runtime &operator=(const Runtime &) = delete;

	// Installs the run hook on `cpu` and starts the recompiled CPU at its current
	// PC (call after Machine::reset()). Returns false (with a message) if the
	// generated code was made from different ROM bytes than this machine holds.
	bool attach(Cpu &cpu, std::string *err);
	void detach();

	const Stats &stats() const { return m_stats; }
	// Interpreter fallback steps by PC, most frequent first.
	std::vector<std::pair<uint32_t, uint64_t>> fallback_pcs(size_t max) const;
	bool record_fallback_pcs = true;

	// --- used by generated code via tlcs900_access<0> ---
	Fn lookup(uint32_t pc) const
	{
		const uint32_t off = pc - m_lo;
		if (off < m_span) {
			const int32_t i = m_index[off];
			if (i >= 0)
				return m_fns[size_t(i)];
		}
		return nullptr;
	}

	Cpu *m_cpu = nullptr;
	bool m_step_open = false;  // an interrupt was accepted; the handler's first instruction is part of this step
	int m_depth = 0;           // nested C++ calls made for emulated calls/interrupts
	// Deeper than this, the C++ stack is unwound to the trampoline (the emulated
	// stack is untouched; returns then re-dispatch by PC). Lowering it only costs
	// speed, which cf2-verify --max-depth uses to exercise that path.
	int max_depth = 4096;
	// Trampoline builds (CF2_TRAMPOLINE): the tail jump a routine returned with,
	// run next by R::invoke(). Always present so the layout is the same everywhere.
	Fn m_tail_fn = nullptr;
	uint32_t m_tail_pc = 0;
	Stats m_stats;
	std::unordered_map<uint32_t, uint64_t> m_fallback_pcs;
	// ROM addresses where the interpreter took over (entry or call target): code the
	// function list is missing. cf2-verify --write-entries saves them.
	std::unordered_map<uint32_t, uint64_t> m_rom_fallback_entries;
	std::unique_ptr<Fiber> m_fiber;

	// Phase 5 overrides (override.cpp). Replaces the whole set; an empty set turns
	// them off. Returns false (with a message) for an address that is not a
	// routine entry of the generated code.
	bool set_overrides(std::vector<Override> list, std::string *err);
	const std::vector<Override> &overrides() const { return m_ov; }
	const Override *find_override(uint32_t a) const
	{
		const uint32_t off = a - m_lo;
		if (off < m_span && !m_ov_index.empty()) {
			const int32_t i = m_ov_index[off];
			if (i >= 0)
				return &m_ov[size_t(i)];
		}
		return nullptr;
	}
	bool m_ov_on = false;  // any override installed (checked at every routine entry)
	// Per override: entries and states charged (same order as overrides()).
	std::vector<std::pair<uint64_t, uint64_t>> m_ov_counts;

	static int run_hook(void *ctx, int cycles);
	static void fiber_main(void *ctx);

private:
	const GenTable &m_table;
	uint32_t m_lo = 0, m_span = 0;
	std::vector<int32_t> m_index;
	std::vector<Fn> m_fns;
	std::vector<Override> m_ov;
	std::vector<int32_t> m_ov_index;  // code offset -> index in m_ov, -1 = none
};

// Named CPU state for lockstep comparison: every register and every piece of
// interpreter state that carries from one instruction to the next (the opcode
// prefetch queue excluded: recompiled code does not refill it, see notes).
struct Field {
	std::string name;
	uint64_t value;
};
void cpu_fields(Cpu &c, std::vector<Field> &out);

struct Unwind {};

} // namespace cf2rt

template <>
struct tlcs900_access<0> {
	using Cpu = cf2rt::Cpu;
	using Fn = cf2rt::Fn;

	static cf2rt::Runtime &rt(Cpu &c) { return *static_cast<cf2rt::Runtime *>(c.run_hook_ctx); }

	// Start of an interpreter step for the instruction at `a` (the PC equals `a`).
	// Returns true if an interrupt was accepted: the handler then ran as a nested
	// call and the caller must re-dispatch on the PC.
	static inline bool begin(Cpu &c, uint32_t a)
	{
		cf2rt::Runtime &r = rt(c);
		if (CF2_UNLIKELY(r.m_step_open)) {
			r.m_step_open = false;
		} else {
			c.m_cycles = 0;
			if (c.m_check_irqs) {
				if (c.m_irq_inhibit) {
					c.m_irq_inhibit = false;
				} else {
					c.m_pc.d = a;  // lifted (--readable) code does not store the PC as it goes
					if (accept_irq(c))
						return true;
				}
			} else {
				c.m_irq_inhibit = false;
			}
		}
		c.m_insn_pc = a;
		if (CF2_UNLIKELY(c.trace_hook != nullptr))
			c.trace_hook(c.trace_ctx);
		++r.m_stats.native;
		return false;
	}

	// End of an interpreter step.
	static inline void end(Cpu &c)
	{
		c.tmp95c061_device::tlcs900_handle_ad();
		c.tmp95c061_device::tlcs900_handle_timers();
		c.tmp95c061_device::tlcs900_check_hdma();
		c.m_icount -= c.m_cycles;
		if (c.m_icount <= 0)
			yield(c);
	}

	// Emulated call with a known target routine `f` at `t` (PC is normally t).
	static inline void call(Cpu &c, Fn f, uint32_t t)
	{
		cf2rt::Runtime &r = rt(c);
		if (++r.m_depth > r.max_depth)
			unwind(c);
		++r.m_stats.calls;
		if (c.m_pc.d == t)
			invoke(c, f, t);
		else
			run_at(c, c.m_pc.d);
		--r.m_depth;
	}

	// Every non-tail call of a generated routine goes through here: with the
	// trampoline it also runs the chain of tail jumps the routine returned with.
	static inline void invoke(Cpu &c, Fn f, uint32_t pc)
	{
		f(c, pc);
#if defined(CF2_TRAMPOLINE)
		cf2rt::Runtime &r = rt(c);
		while (Fn g = r.m_tail_fn) {
			r.m_tail_fn = nullptr;
			g(c, r.m_tail_pc);
		}
#endif
	}
	// CF2_TAIL without musttail: record the jump; the caller's invoke() runs it.
	static inline void tail(Cpu &c, Fn f, uint32_t pc)
	{
		cf2rt::Runtime &r = rt(c);
		r.m_tail_fn = f;
		r.m_tail_pc = pc;
	}
	// Emulated call to wherever the PC now points.
	static void call(Cpu &c);

	// Phase 5 overrides (override.cpp). Generated code checks, at the label of
	// every routine entry and before its begin(): if ov_on(), ov_enter() returns
	// 0 = no override here (carry on), 1 = the override ran and returned (the
	// routine's RET was done: `return`), 2 = an interrupt was taken at the entry
	// step first (`goto unwound`, which re-dispatches and comes back here).
	static inline bool ov_on(Cpu &c) { return rt(c).m_ov_on; }
	static int ov_enter(Cpu &c, uint32_t a);

	// Runs code from `pc` (== the PC) until it returns: generated code if there is
	// any for `pc`, else the interpreter.
	static void run_at(Cpu &c, uint32_t pc);
	// After a recompiled HALT: halted steps until an interrupt, which runs nested.
	static void halt_wait(Cpu &c);

	// --readable fast block: true if the next `total` states of register-only
	// lifted code can run as one step-batch with exactly the interpreter's
	// result: nothing pending, no interrupt can be raised (no timer match, A/D end
	// or micro-DMA within `total` states), the slice will not end, no tracing.
	static inline bool block(Cpu &c, int total)
	{
		return !c.m_check_irqs && !rt(c).m_step_open && c.trace_hook == nullptr && c.m_icount > total &&
		       c.recomp_quiet(total);
	}
	// After a fast block of `n` instructions ending at `last` (whose own count is
	// `last_cycles`; the next instruction is at `next_pc`): what the interpreter's
	// per-step bookkeeping would have left.
	static inline void block_end(Cpu &c, uint32_t last, uint32_t next_pc, int total, int last_cycles, int n)
	{
		cf2rt::Runtime &r = rt(c);
		c.m_pc.d = next_pc;
		c.m_irq_inhibit = false;  // every begin() with nothing pending clears it
		c.m_insn_pc = last;
		c.m_cycles = total;
		c.tmp95c061_device::tlcs900_handle_ad();      // idle (checked by block())
		c.tmp95c061_device::tlcs900_handle_timers();  // no match: one call == n calls
		c.tmp95c061_device::tlcs900_check_hdma();     // idle (checked by block())
		c.m_icount -= total;                          // stays > 0: no yield inside
		c.m_cycles = last_cycles;
		r.m_stats.native += uint64_t(n);
		++r.m_stats.block_entries;
		r.m_stats.block_insns += uint64_t(n);
	}

	// --readable: end of a lifted instruction (which does not store the PC as it
	// goes): the PC is made current before the machine can see it.
	static inline void end(Cpu &c, int n, uint32_t next_pc)
	{
		c.m_cycles += n;
		c.tmp95c061_device::tlcs900_handle_ad();
		c.tmp95c061_device::tlcs900_handle_timers();
		c.tmp95c061_device::tlcs900_check_hdma();
		c.m_icount -= c.m_cycles;
		if (c.m_icount <= 0) {
			c.m_pc.d = next_pc;
			yield(c);
		}
	}

	static bool accept_irq(Cpu &c);  // check_irqs part of begin(); true if taken
	static void yield(Cpu &c);
	[[noreturn]] static void unwind(Cpu &c);
};
