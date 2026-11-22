// SPDX-License-Identifier: MIT
// Phase 5 overrides: hand-written routines in place of generated ones.
//
// When control reaches a routine entry that has an override (generated code
// checks at the entry label, see rt.h ov_enter and src/recomp/main.cpp):
//   1. the entry instruction's step starts as usual (begin(): interrupt check);
//   2. the override does the routine's work on the registers and memory;
//   3. the routine's RET is done (PC popped from the stack);
//   4. the CPU states the override charged pass as idle steps at the return
//      address, in chunks, so timers, DMA and interrupts keep running.
// Hand-written code is not cycle-exact, so a run with overrides is not in
// lockstep with the interpreter; cf2-fntest and cf2-gamecheck verify it.
#include "override.h"

#include "game/routines.h"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <unordered_set>

using R = tlcs900_access<0>;
using Cpu = cf2rt::Cpu;

// Register access for the bridge to readable code (current bank, system SP).
template <>
struct tlcs900_access<20> {
	static void load(Cpu &c, cf2::game::Regs &r)
	{
		const int b = c.m_regbank;
		r.xwa = c.m_xwa[b].d;
		r.xbc = c.m_xbc[b].d;
		r.xde = c.m_xde[b].d;
		r.xhl = c.m_xhl[b].d;
		r.xix = c.m_xix.d;
		r.xiy = c.m_xiy.d;
		r.xiz = c.m_xiz.d;
		r.xsp = c.m_xssp.d;
		r.f = c.m_sr.b.l;
	}
	static void store(Cpu &c, const cf2::game::Regs &r)
	{
		const int b = c.m_regbank;
		c.m_xwa[b].d = r.xwa;
		c.m_xbc[b].d = r.xbc;
		c.m_xde[b].d = r.xde;
		c.m_xhl[b].d = r.xhl;
		c.m_xix.d = r.xix;
		c.m_xiy.d = r.xiy;
		c.m_xiz.d = r.xiz;
		c.m_xssp.d = r.xsp;
		c.m_sr.b.l = r.f;
	}
};

namespace {

// Memory as the CPU sees it (the machine's bus), byte by byte like the core.
class CpuBus final : public cf2::game::Bus {
public:
	explicit CpuBus(Cpu &c) : m_c(c) {}
	uint8_t read8(uint32_t a) override { return m_c.read_byte(a & 0xffffff); }
	void write8(uint32_t a, uint8_t v) override { m_c.write_byte(a & 0xffffff, v); }

private:
	Cpu &m_c;
};

struct Binding {
	const cf2::game::Routine *routine;
	bool poison;
	uint64_t *rng;
};

uint64_t g_rng = 0x9e3779b97f4a7c15ull;
std::deque<Binding> g_bindings;  // stable addresses for Override::data

uint32_t next_random(uint64_t &s)
{
	s ^= s << 13;
	s ^= s >> 7;
	s ^= s << 17;
	return uint32_t(s >> 16);
}

int run_game_routine(Cpu &c, const void *data)
{
	const Binding &b = *static_cast<const Binding *>(data);
	cf2::game::Regs regs;
	tlcs900_access<20>::load(c, regs);
	CpuBus bus(c);
	b.routine->run(regs, bus);
	if (b.poison) {
		const cf2::game::RegMask &m = b.routine->unused;
		auto mix = [&](uint32_t &v, uint32_t mask) { v = (v & ~mask) | (next_random(*b.rng) & mask); };
		mix(regs.xwa, m.xwa);
		mix(regs.xbc, m.xbc);
		mix(regs.xde, m.xde);
		mix(regs.xhl, m.xhl);
		mix(regs.xix, m.xix);
		mix(regs.xiy, m.xiy);
		mix(regs.xiz, m.xiz);
		regs.f = uint8_t((regs.f & ~m.f) | (next_random(*b.rng) & m.f));
	}
	tlcs900_access<20>::store(c, regs);
	return bus.charged();
}

constexpr int kChargeChunk = 16;  // states per idle step while an override's time passes

} // namespace

int R::ov_enter(Cpu &c, uint32_t a)
{
	cf2rt::Runtime &r = rt(c);
	const cf2rt::Override *o = r.find_override(a);
	if (!o)
		return 0;
	if (begin(c, a))
		return 2;  // an interrupt came first; the caller re-dispatches back here
	int left = std::max(1, o->run(c, o->data));
	// the routine's RET
	c.m_pc.d = c.RDMEML(c.m_xssp.d);
	c.m_xssp.d += 4;
	const uint32_t ret = c.m_pc.d;
	auto &counts = r.m_ov_counts[size_t(o - r.overrides().data())];
	++counts.first;
	counts.second += uint64_t(left);
	++r.m_stats.override_calls;
	r.m_stats.override_states += uint64_t(left);
	// the entry step carries the first chunk; idle steps at the return address
	// carry the rest, each of which may take an interrupt
	int chunk = std::min(left, kChargeChunk);
	c.m_cycles += chunk;
	left -= chunk;
	end(c);
	while (left > 0 && c.m_pc.d == ret) {
		if (begin(c, ret))
			continue;
		chunk = std::min(left, kChargeChunk);
		c.m_cycles += chunk;
		left -= chunk;
		end(c);
	}
	return 1;
}

namespace cf2rt {

bool Runtime::set_overrides(std::vector<Override> list, std::string *err)
{
	std::unordered_set<uint32_t> entries;
	for (uint32_t i = 0; i < m_table.function_count; ++i)
		entries.insert(m_table.functions[i].addr);
	for (const Override &o : list) {
		if (!entries.count(o.addr)) {
			if (err) {
				char buf[160];
				std::snprintf(buf, sizeof(buf),
				              "override %s: %06X is not a routine entry of the generated code (add it to the function list)",
				              o.name, o.addr);
				*err = buf;
			}
			return false;
		}
	}
	m_ov = std::move(list);
	m_ov_counts.assign(m_ov.size(), { 0, 0 });
	m_ov_index.clear();
	if (!m_ov.empty()) {
		m_ov_index.assign(m_span, -1);
		for (size_t i = 0; i < m_ov.size(); ++i)
			m_ov_index[m_ov[i].addr - m_lo] = int32_t(i);
	}
	m_ov_on = !m_ov.empty();
	return true;
}

bool use_game_code(Runtime &rt, const std::string &list, bool poison, std::string *err)
{
	std::vector<const cf2::game::Routine *> sel;
	if (!cf2::game::select_routines(list, sel, err))
		return false;
	std::vector<Override> ov;
	for (const cf2::game::Routine *r : sel) {
		g_bindings.push_back(Binding{ r, poison, &g_rng });
		ov.push_back(Override{ r->addr, r->name, &run_game_routine, &g_bindings.back() });
	}
	return rt.set_overrides(std::move(ov), err);
}

bool use_game_code_from_env(Runtime &rt, std::string *err)
{
	const char *list = std::getenv("CF2_GAME");
	if (!list || !*list)
		return true;
	const char *p = std::getenv("CF2_GAME_POISON");
	return use_game_code(rt, list, p && *p == '1', err);
}

} // namespace cf2rt
