// SPDX-License-Identifier: MIT
// cf2-fntest: function-level differential test of readable game code
// (src/game/) against the ROM routines it replaces.
//
//   cf2-fntest --rom PATH --input SCRIPT [--frames N] [--save PATH] [--lang ja|en]
//              [--routines LIST] [--max-report K] [--stop-on-fail] [--pin-reads HEX,...] [--quiet]
//              [--synthetic] [--list]
//
// --synthetic: after the run, also inputs no script produces (every control and
// insert code, prompts, choices and menus in both layouts, full areas, every card
// number, text id and glyph), each from the first captured text.draw_text state.
//              [--list]
//
// Plays SCRIPT on the interpreter. Every time an instruction is about to run at
// the entry of a selected routine (whether reached by a call, a jump or a loop
// back to it, exactly where the recompiled runtime would run the override), it
// takes a snapshot (all CPU registers, work RAM 0x4000-0x7FFF, K2GE 0x8000-0xBFFF)
// and runs, from that snapshot:
//   - the ROM routine, on a second interpreter machine, with interrupts masked
//     (SR IFF = 7), until it returns (stack pointer above the entry SP);
//   - the readable routine, on a flat test bus holding the same RAM/VRAM and the
//     ROM, followed by the RET.
// Then it compares: the current-bank registers, XIX/XIY/XIZ, XSP, the return PC
// and F (except the bits the routine's table entry lists as unused), that the
// ROM routine left the other register banks and the high byte of SR alone, and
// every byte of RAM and VRAM except the dead stack below the entry SP that the
// ROM routine used. Any access by the readable routine outside ROM/RAM/VRAM
// fails the entry. The live run then carries on unchanged.
//
// SCRIPT runs with the fresh-cart flash unless --save names a save file (read
// only; never written).
// Exit code: 0 = every entry passed, 1 = usage/IO error, 3 = a mismatch.
#include "../../ngpc/input_script.h"
#include "../../ngpc/machine.h"
#include "game/routines.h"

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using cf2::game::Regs;
using cf2::game::RegMask;
using cf2::game::Routine;

namespace {

constexpr uint32_t kMemLo = 0x4000, kMemHi = 0xC000;  // work RAM, Z80 RAM, K2GE
constexpr size_t kMemSize = kMemHi - kMemLo;
constexpr long kStepLimit = 2'000'000;

struct CpuState {
	uint32_t bank[4][4];  // [bank][xwa, xbc, xde, xhl]
	uint32_t xix, xiy, xiz, xsp, pc;
	uint16_t sr;
};

CpuState read_cpu(ngpc::Cpu &c)
{
	CpuState s{};
	for (int b = 0; b < 4; ++b) {
		s.bank[b][0] = c.xwa(b);
		s.bank[b][1] = c.xbc(b);
		s.bank[b][2] = c.xde(b);
		s.bank[b][3] = c.xhl(b);
	}
	s.xix = c.xix();
	s.xiy = c.xiy();
	s.xiz = c.xiz();
	s.xsp = c.xsp();
	s.pc = c.pc();
	s.sr = c.sr();
	return s;
}

void write_cpu(ngpc::Cpu &c, const CpuState &s)
{
	for (int b = 0; b < 4; ++b) {
		c.xwa(b) = s.bank[b][0];
		c.xbc(b) = s.bank[b][1];
		c.xde(b) = s.bank[b][2];
		c.xhl(b) = s.bank[b][3];
	}
	c.xix() = s.xix;
	c.xiy() = s.xiy;
	c.xiz() = s.xiz;
	c.xsp() = s.xsp;
	c.set_sr(s.sr);
	c.set_pc(s.pc);
}

// Flat memory for the readable routine: ROM, and a copy of RAM/VRAM.
class FlatBus final : public cf2::game::Bus {
public:
	FlatBus(const std::vector<uint8_t> &rom, std::vector<uint8_t> &mem) : m_rom(rom), m_mem(mem) {}
	uint8_t read8(uint32_t a) override
	{
		a &= 0xffffff;
		if (a >= kMemLo && a < kMemHi)
			return m_mem[a - kMemLo];
		if (a >= 0x200000 && a < 0x200000 + m_rom.size())
			return m_rom[a - 0x200000];
		bad(a, "read");
		return 0xff;
	}
	void write8(uint32_t a, uint8_t v) override
	{
		a &= 0xffffff;
		if (a >= kMemLo && a < kMemHi) {
			m_mem[a - kMemLo] = v;
			return;
		}
		bad(a, "write");
	}
	std::vector<std::string> errors;

	// ROM routines the readable code calls (Bus::call_rom) run on `machine` (the
	// scratch interpreter, whose ROM run is finished by then) from this bus's
	// memory, with interrupts masked like the ROM routine under test, and their
	// memory comes back here. `base` gives the registers the call does not carry
	// (other banks, SR).
	ngpc::Machine *machine = nullptr;
	CpuState base{};
	uint64_t rom_call_states = 0, rom_calls = 0;
	bool call_rom(uint32_t addr, Regs &r) override;

private:
	void bad(uint32_t a, const char *what)
	{
		if (errors.size() < 8) {
			char buf[64];
			std::snprintf(buf, sizeof(buf), "%s of %06X outside ROM/RAM/VRAM", what, a);
			errors.push_back(buf);
		}
	}
	const std::vector<uint8_t> &m_rom;
	std::vector<uint8_t> &m_mem;
};

bool FlatBus::call_rom(uint32_t addr, Regs &r)
{
	if (!machine)
		return false;
	ngpc::Machine &m = *machine;
	std::memcpy(m.ram().data(), m_mem.data(), 0x4000);
	std::memcpy(m.video().vram.data(), m_mem.data() + 0x4000, 0x4000);
	CpuState s = base;
	const int bank = (s.sr >> 8) & 3;
	s.bank[bank][0] = r.xwa;
	s.bank[bank][1] = r.xbc;
	s.bank[bank][2] = r.xde;
	s.bank[bank][3] = r.xhl;
	s.xix = r.xix;
	s.xiy = r.xiy;
	s.xiz = r.xiz;
	s.xsp = r.xsp - 4;
	s.sr = uint16_t((base.sr & 0xff00) | 0x7000 | r.f);
	s.pc = addr;
	ngpc::Cpu &c = m.cpu();
	write_cpu(c, s);
	const uint32_t ret = 0x2000FB;  // any address: the routine's RET pops it
	m.ram()[s.xsp - 0x4000] = uint8_t(ret);
	m.ram()[s.xsp - 0x4000 + 1] = uint8_t(ret >> 8);
	m.ram()[s.xsp - 0x4000 + 2] = uint8_t(ret >> 16);
	m.ram()[s.xsp - 0x4000 + 3] = 0;
	long steps = 0;
	bool returned = false;
	while (steps++ < kStepLimit) {
		rom_call_states += uint64_t(c.run(1));
		if (c.xsp() > s.xsp) {
			returned = true;
			break;
		}
	}
	++rom_calls;
	const CpuState o = read_cpu(c);
	std::memcpy(m_mem.data(), m.ram().data(), 0x4000);
	std::memcpy(m_mem.data() + 0x4000, m.video().vram.data(), 0x4000);
	r.xwa = o.bank[bank][0];
	r.xbc = o.bank[bank][1];
	r.xde = o.bank[bank][2];
	r.xhl = o.bank[bank][3];
	r.xix = o.xix;
	r.xiy = o.xiy;
	r.xiz = o.xiz;
	r.f = uint8_t(o.sr);
	// the other register banks (BIOS calls use bank 3) carry on to the next call
	for (int b = 0; b < 4; ++b)
		if (b != bank)
			for (int k = 0; k < 4; ++k)
				base.bank[b][k] = o.bank[b][k];
	const bool ok = returned && (o.pc & 0xffffff) == ret && o.xsp == s.xsp + 4;
	if (!ok && errors.size() < 8) {
		char buf[96];
		std::snprintf(buf, sizeof(buf), "ROM call %06X did not return normally", addr);
		errors.push_back(buf);
	}
	return ok;
}

struct Result {
	uint64_t entries = 0, passed = 0, failed = 0;
	uint64_t rom_states = 0, rom_states_max = 0, charged = 0, rom_calls = 0;
	uint64_t first_frame = 0;
	std::vector<std::string> reports;
	// --cost-report: the entries whose charge is furthest from the ROM's states
	std::vector<std::pair<int64_t, std::string>> costs;
};

std::string hex32(uint32_t v)
{
	char b[16];
	std::snprintf(b, sizeof(b), "%08X", v);
	return b;
}

struct Tester {
	ngpc::Machine *live = nullptr;
	ngpc::Machine *scratch = nullptr;
	std::vector<uint8_t> rom;
	std::map<uint32_t, const Routine *> by_addr;
	std::vector<uint8_t> is_entry;  // indexed by address - 0x200000
	std::map<const Routine *, Result> results;
	size_t max_report = 4;
	size_t cost_report = 0;
	bool stop_on_fail = false, stopped = false;
	bool any_fail = false;
	std::vector<uint8_t> snap_mem, rom_mem, hand_mem;

	void copy_mem_from(ngpc::Machine &m, std::vector<uint8_t> &out)
	{
		out.resize(kMemSize);
		std::memcpy(out.data(), m.ram().data(), 0x4000);
		std::memcpy(out.data() + 0x4000, m.video().vram.data(), 0x4000);
	}
	void copy_mem_to(const std::vector<uint8_t> &in, ngpc::Machine &m)
	{
		std::memcpy(m.ram().data(), in.data(), 0x4000);
		std::memcpy(m.video().vram.data(), in.data() + 0x4000, 0x4000);
	}

	void on_insn()
	{
		ngpc::Cpu &c = live->cpu();
		const uint32_t pc = c.insn_pc();
		if (pc < 0x200000 || pc - 0x200000 >= is_entry.size() || !is_entry[pc - 0x200000] || stopped)
			return;
		test(*by_addr[pc], c);
	}

	// The first captured entry of text.draw_text: a real machine state the
	// synthetic cases start from (--synthetic).
	bool have_base = false;
	CpuState base_cpu{};
	std::vector<uint8_t> base_mem;

	void test(const Routine &r, ngpc::Cpu &c)
	{
		CpuState in = read_cpu(c);
		in.pc = c.insn_pc();
		copy_mem_from(*live, snap_mem);
		if (!have_base && r.addr == 0x205FE2) {
			have_base = true;
			base_cpu = in;
			base_mem = snap_mem;
		}
		check_case(r, in, results[&r], live->frame_number());
	}

	// Runs both versions from `in` + snap_mem and compares them.
	void check_case(const Routine &r, const CpuState &in, Result &res, uint64_t frame)
	{
		if (res.entries == 0)
			res.first_frame = frame;
		++res.entries;

		// 1. the ROM routine on the scratch interpreter, interrupts masked
		CpuState rs = in;
		rs.sr = uint16_t(in.sr | 0x7000);
		copy_mem_to(snap_mem, *scratch);
		ngpc::Cpu &s = scratch->cpu();
		write_cpu(s, rs);
		uint32_t min_sp = in.xsp;
		uint64_t states = 0;
		long steps = 0;
		bool returned = false;
		while (steps < kStepLimit) {
			states += uint64_t(s.run(1));
			++steps;
			min_sp = std::min(min_sp, s.xsp());
			if (s.xsp() > in.xsp) {
				returned = true;
				break;
			}
		}
		CpuState out = read_cpu(s);
		copy_mem_from(*scratch, rom_mem);
		res.rom_states += states;
		res.rom_states_max = std::max(res.rom_states_max, states);

		// 2. the readable routine on the flat bus, then the RET
		hand_mem = snap_mem;
		FlatBus bus(rom, hand_mem);
		bus.machine = scratch;
		bus.base = rs;
		const int bank = (in.sr >> 8) & 3;
		Regs regs;
		regs.xwa = in.bank[bank][0];
		regs.xbc = in.bank[bank][1];
		regs.xde = in.bank[bank][2];
		regs.xhl = in.bank[bank][3];
		regs.xix = in.xix;
		regs.xiy = in.xiy;
		regs.xiz = in.xiz;
		regs.xsp = in.xsp;
		regs.f = uint8_t(in.sr);
		r.run(regs, bus);
		const uint32_t ret_pc = bus.read32(regs.xsp) & 0xffffff;
		regs.xsp += 4;
		res.charged += uint64_t(bus.charged()) + bus.rom_call_states;  // ROM calls take their own time
		res.rom_calls += bus.rom_calls;
		if (cost_report) {
			const int64_t charged = int64_t(bus.charged() + bus.rom_call_states);
			const int64_t gap = charged - int64_t(states);
			char buf[200];
			std::snprintf(buf, sizeof(buf), "frame %" PRIu64 ": ROM %" PRIu64 ", charged %lld; XWA=%08X XBC=%08X XDE=%08X XHL=%08X",
			              frame, states, (long long)charged, in.bank[(in.sr >> 8) & 3][0], in.bank[(in.sr >> 8) & 3][1],
			              in.bank[(in.sr >> 8) & 3][2], in.bank[(in.sr >> 8) & 3][3]);
			res.costs.emplace_back(gap < 0 ? -gap : gap, buf);
			std::sort(res.costs.begin(), res.costs.end(), [](auto &x, auto &y) { return x.first > y.first; });
			if (res.costs.size() > cost_report)
				res.costs.pop_back();
		}

		// 3. compare
		std::vector<std::string> diffs;
		if (!returned)
			diffs.push_back("ROM routine did not return within " + std::to_string(kStepLimit) + " steps");
		for (const std::string &e : bus.errors)
			diffs.push_back("readable routine: " + e);
		const RegMask &u = r.unused;
		auto reg = [&](const char *name, uint32_t a, uint32_t b, uint32_t mask) {
			if ((a ^ b) & ~mask)
				diffs.push_back(std::string(name) + ": ROM " + hex32(a) + ", readable " + hex32(b));
		};
		reg("XWA", out.bank[bank][0], regs.xwa, u.xwa);
		reg("XBC", out.bank[bank][1], regs.xbc, u.xbc);
		reg("XDE", out.bank[bank][2], regs.xde, u.xde);
		reg("XHL", out.bank[bank][3], regs.xhl, u.xhl);
		reg("XIX", out.xix, regs.xix, u.xix);
		reg("XIY", out.xiy, regs.xiy, u.xiy);
		reg("XIZ", out.xiz, regs.xiz, u.xiz);
		reg("XSP", out.xsp, regs.xsp, 0);
		reg("PC", out.pc & 0xffffff, ret_pc, 0);
		if ((uint8_t(out.sr) ^ regs.f) & ~u.f)
			diffs.push_back("F: ROM " + hex32(uint8_t(out.sr)) + ", readable " + hex32(regs.f) + " (unused mask " +
			                hex32(u.f) + ")");
		if ((out.sr & 0x8f00) != (in.sr & 0x8f00))
			diffs.push_back("ROM routine changed SR high byte: " + hex32(in.sr) + " -> " + hex32(out.sr));
		// Other banks: left alone by the ROM routine, or (when the readable routine
		// calls ROM code) the same as after the readable routine's ROM calls.
		for (int b = 0; b < 4; ++b)
			for (int k = 0; k < 4; ++k) {
				if (b == bank)
					continue;
				const uint32_t want = bus.rom_calls ? bus.base.bank[b][k] : in.bank[b][k];
				if (out.bank[b][k] != want) {
					diffs.push_back("register bank " + std::to_string(b) + " differs: ROM " + hex32(out.bank[b][k]) +
					                ", expected " + hex32(want));
					break;
				}
			}
		size_t mem_diffs = 0;
		for (size_t i = 0; i < kMemSize; ++i) {
			const uint32_t a = kMemLo + uint32_t(i);
			if (a >= min_sp && a < in.xsp)
				continue;  // dead stack the ROM routine used
			if (rom_mem[i] != hand_mem[i]) {
				if (mem_diffs < 12) {
					char buf[96];
					std::snprintf(buf, sizeof(buf), "mem %04X: before %02X, ROM %02X, readable %02X", a, snap_mem[i],
					              rom_mem[i], hand_mem[i]);
					diffs.push_back(buf);
				}
				++mem_diffs;
			}
		}
		if (mem_diffs > 12)
			diffs.push_back(std::to_string(mem_diffs) + " differing bytes in total");

		if (diffs.empty()) {
			++res.passed;
			return;
		}
		++res.failed;
		any_fail = true;
		if (res.reports.size() < max_report) {
			std::string rep;
			char buf[256];
			std::snprintf(buf, sizeof(buf),
			              "  entry %" PRIu64 " (frame %" PRIu64 ") from %06X: XWA=%08X XBC=%08X XDE=%08X XHL=%08X XIX=%08X "
			              "XIY=%08X XIZ=%08X XSP=%08X SR=%04X\n",
			              res.entries, frame, unsigned(bus_read32(snap_mem, in.xsp)), in.bank[bank][0],
			              in.bank[bank][1], in.bank[bank][2], in.bank[bank][3], in.xix, in.xiy, in.xiz, in.xsp, in.sr);
			rep += buf;
			if (!case_label.empty())
				rep += "    case: " + case_label + "\n";
			for (const std::string &d : diffs)
				rep += "    " + d + "\n";
			res.reports.push_back(rep);
		}
		if (stop_on_fail)
			stopped = true;
	}

	static uint32_t bus_read32(const std::vector<uint8_t> &mem, uint32_t a)
	{
		if (a < kMemLo || a + 3 >= kMemHi)
			return 0;
		const size_t i = a - kMemLo;
		return uint32_t(mem[i]) | uint32_t(mem[i + 1]) << 8 | uint32_t(mem[i + 2]) << 16 | uint32_t(mem[i + 3]) << 24;
	}

	// --- synthetic cases (--synthetic) -------------------------------------------
	// Inputs no script produces: every text control code and insert code, prompts
	// and choices in both layouts, full areas, and every card number. Each case
	// starts from the base snapshot with a string written to free RAM and the
	// registers set; both versions run from it as for a captured entry.
	std::string case_label;
	std::map<const Routine *, Result> synthetic;
	static constexpr uint32_t kText = 0x6000;   // synthetic strings go here
	static constexpr uint32_t kRet = 0x2000FB;  // fake return address (main loop)

	void poke(std::vector<uint8_t> &m, uint32_t a, uint8_t v) { m[a - kMemLo] = v; }
	void poke16(std::vector<uint8_t> &m, uint32_t a, uint16_t v)
	{
		poke(m, a, uint8_t(v));
		poke(m, a + 1, uint8_t(v >> 8));
	}

	void run_case(const Routine &r, CpuState in, const std::string &label)
	{
		case_label = label;
		const int bank = (in.sr >> 8) & 3;
		in.pc = r.addr;
		in.xsp = base_cpu.xsp - 4;
		poke16(snap_mem, in.xsp, uint16_t(kRet));
		poke16(snap_mem, in.xsp + 2, uint16_t(kRet >> 16));
		(void)bank;
		check_case(r, in, synthetic[&r], 0);
		case_label.clear();
	}

	// Sets up a text case: the string, the argument ring, the window variables.
	void text_case(const Routine &r, const std::vector<uint8_t> &str, const std::vector<uint16_t> &args, uint8_t capacity,
	               uint8_t row_width, uint8_t paper, uint8_t ink, uint8_t layout, uint8_t alt, uint8_t row0,
	               const std::string &label)
	{
		snap_mem = base_mem;
		for (size_t i = 0; i < str.size(); ++i)
			poke(snap_mem, kText + uint32_t(i), str[i]);
		poke(snap_mem, kText + uint32_t(str.size()), 0);
		for (size_t i = 0; i < 8; ++i)
			poke16(snap_mem, 0x4140 + 2 * uint32_t(i), i < args.size() ? args[i] : uint16_t(0x1111 * (i + 1)));
		poke16(snap_mem, 0x4118, 0);
		poke(snap_mem, 0x411C, uint8_t(args.size()));
		poke(snap_mem, 0x4158, layout);
		poke(snap_mem, 0x412A, alt);
		poke(snap_mem, 0x4120, row0);
		CpuState in = base_cpu;
		const int bank = (in.sr >> 8) & 3;
		in.bank[bank][0] = uint32_t(paper) << 24 | uint32_t(ink) << 16 | 0x1234;
		in.bank[bank][1] = (in.bank[bank][1] & 0xffff0000u) | 0x0080;     // first tile 0x80
		in.bank[bank][2] = kText;
		in.bank[bank][3] = uint32_t(capacity) << 8 | row_width;
		if (r.addr == 0x206589)  // the name drawer continues the renderer's area: QH = capacity, H = L = 0
			in.bank[bank][3] = uint32_t(capacity) << 24 | uint32_t(row_width) << 16;
		in.xiz = kText;                                                    // draw_name reads XIZ
		in.xix = 0xA000 + 16 * 0x80;
		run_case(r, in, label);
	}

	void run_synthetic(const std::vector<const Routine *> &sel)
	{
		if (!have_base) {
			std::printf("synthetic: no captured text.draw_text entry to start from\n");
			return;
		}
		auto selected = [&](uint32_t a) -> const Routine * {
			for (const Routine *r : sel)
				if (r->addr == a)
					return r;
			return nullptr;
		};
		const std::vector<uint8_t> G = { 0x41, 0x42, 0x43 };
		auto cat = [](std::initializer_list<std::vector<uint8_t>> parts) {
			std::vector<uint8_t> o;
			for (auto &p : parts)
				o.insert(o.end(), p.begin(), p.end());
			return o;
		};
		struct T {
			std::vector<uint8_t> s;
			std::vector<uint16_t> args;
			const char *what;
		};
		const std::vector<T> texts = {
			{ cat({ G, { 0x0B }, G }), {}, "line break" },
			{ cat({ { 0x0B, 0x0B }, G }), {}, "line breaks at column 0" },
			{ { 0x01, 0x10, 0x02, 0x40, 0x07, 0x00 }, {}, "two-byte glyphs" },
			{ cat({ { 0x0F, 0x08, 0x05 }, G }), {}, "glyph 0F, speaker code" },
			{ cat({ G, { 0x09 }, G, { 0x0B }, G, { 0x0B } }), {}, "2 choices" },
			{ cat({ { 0x0A }, G, { 0x0B }, G, { 0x0B }, G, { 0x0B } }), {}, "3 choices" },
			{ cat({ { 0x0A }, G, { 0x0B, 0x12, 0x0B }, G }), { 100 }, "3 choices, insert in a label, last label ends the string" },
			{ cat({ G, { 0x0C } }), {}, "yes/no" },
			{ cat({ G, { 0x0D } }), {}, "yes/no, cursor on no" },
			{ { 0x0E, 2, 1, 1, 0x0B, 0, 0, 1, 1, 0, 0, 0x41, 0x0B, 4, 1, 0, 0, 0, 0, 0x42, 0x43, 0x0B, 0 }, {}, "menu" },
			{ { 0x0E, 2, 0, 1, 0x0B, 0, 2, 1, 1, 0, 0, 0x41, 0x0B, 200, 0, 0, 0, 0, 0, 0x42, 0x0B, 0 }, {}, "menu, item outside the area" },
			{ { 0x10, 0x11 }, {}, "player and opponent names" },
			{ { 0x12, 0x13, 0x12 }, { 5, 300, 424 }, "card names and ability name" },
			{ { 0x14 }, { 0x42C0 }, "RAM string" },
			{ { 0x15, 0x15 }, { 3000, 2010 }, "main-table strings" },
			{ { 0x16, 0x17 }, { 5, 7 }, "strings 3300+ and 3400+" },
			{ { 0x16 }, { 0x105 }, "string 3300+ (argument above 255)" },
			{ { 0x17 }, { 7 }, "string 3400+" },
			{ { 0x18, 0x18, 0x18 }, { 0, 7, 65535 }, "numbers" },
			{ { 0x19, 0x19 }, { 0x5678, 0x0012, 0xFFFF, 0x00FF }, "24-bit numbers" },
			{ { 0x19 }, { 0x1234 }, "24-bit number with one argument left" },
			{ { 0x12, 0x15, 0x18, 0x19 }, {}, "inserts with no arguments left" },
			{ cat({ { 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F }, G }), {}, "codes 1A-1F" },
			{ cat({ G, G, G, G }), {}, "long text" },
			{ cat({ G, G, { 0x0B }, G }), {}, "long text with a break" },
		};
		struct Area {
			uint8_t capacity, row_width;
		};
		const Area areas[] = { { 40, 20 }, { 6, 3 }, { 4, 4 }, { 3, 2 } };
		const uint8_t colours[][2] = { { 1, 3 }, { 0, 2 }, { 3, 1 } };
		for (uint32_t a : { 0x205FE2u, 0x206425u, 0x206589u }) {
			const Routine *r = selected(a);
			if (!r)
				continue;
			for (const T &t : texts) {
				for (const Area &ar : areas) {
					// numbers in a too small area send the ROM through a bad stack slot
					if ((t.s[0] == 0x18 || t.s[0] == 0x19) && ar.capacity < 8)
						continue;
					for (const auto &col : colours)
						for (uint8_t layout : { 2, 0 })
							for (uint8_t alt : { 0, 1 })
								for (uint8_t row0 : { 0, 5 }) {
									char lb[160];
									std::snprintf(lb, sizeof(lb), "%s; area %u/%u, colours %u/%u, layout %u, alt %u, row0 %u",
									              t.what, ar.capacity, ar.row_width, col[0], col[1], layout, alt, row0);
									text_case(*r, t.s, t.args, ar.capacity, ar.row_width, col[0], col[1], layout, alt, row0, lb);
								}
				}
			}
		}
		// every card number / every text id
		for (uint32_t a : { 0x2518B1u, 0x24CD53u, 0x2183CDu, 0x211D6Fu, 0x211D83u, 0x206651u, 0x206686u }) {
			const Routine *r = selected(a);
			if (!r)
				continue;
			for (uint16_t card = 0; card <= 424; ++card) {
				snap_mem = base_mem;
				CpuState in = base_cpu;
				const int bank = (in.sr >> 8) & 3;
				in.bank[bank][0] = 0x01030000u | card;
				in.bank[bank][1] = 0x00000080u;
				in.bank[bank][3] = 0x00001000u;  // H = 16 tiles
				run_case(*r, in, "card " + std::to_string(card));
			}
		}
		if (const Routine *r = selected(0x2067FF)) {
			for (uint32_t id = 0; id < 6250; ++id) {
				snap_mem = base_mem;
				CpuState in = base_cpu;
				in.bank[(in.sr >> 8) & 3][0] = id;
				run_case(*r, in, "text id " + std::to_string(id));
			}
		}
		// number formatting: values around every digit boundary, every width, both digit sets
		if (const Routine *r = selected(0x2182B1)) {
			const uint16_t values[] = { 0, 1, 9, 10, 42, 99, 100, 255, 256, 999, 1000, 4096, 9999, 10000, 25600, 32767, 65535 };
			for (uint16_t v : values)
				for (uint8_t w = 0; w < 8; ++w)
					for (uint8_t big : { 0, 0xFF }) {
						snap_mem = base_mem;
						CpuState in = base_cpu;
						const int bank = (in.sr >> 8) & 3;
						in.bank[bank][0] = 0xABCD0000u | v;
						in.bank[bank][1] = uint32_t(big) << 8 | w;
						in.bank[bank][3] = 0x6010;
						run_case(*r, in, "number " + std::to_string(v) + " width " + std::to_string(w));
					}
		}
		// card list cells: every card of every tab, rows 0-7, owned/in-deck counts varied
		for (uint32_t a : { 0x2522ADu, 0x2522C9u, 0x252326u, 0x252315u, 0x2533B3u, 0x2533CAu, 0x2533D4u }) {
			const Routine *r = selected(a);
			if (!r)
				continue;
			const uint16_t firsts[] = { 1, 161, 321, 385 };
			for (uint16_t first : firsts)
				for (uint16_t idx = 0; idx < 160 && first + idx <= 424; ++idx) {
					snap_mem = base_mem;
					const uint32_t rec = 0x6100;
					poke16(snap_mem, rec + 0x44, first);
					poke16(snap_mem, rec + 0x30, 0x6200);
					poke16(snap_mem, rec + 0x32, 0x6280);
					poke(snap_mem, 0x6200 + 0x53, uint8_t(idx));
					const uint16_t card = uint16_t(first + idx);
					poke(snap_mem, 0x64F6 + card, uint8_t((idx * 37) & 0xFF));  // owned (bit 7 a flag)
					poke(snap_mem, 0x510E + card, uint8_t(idx % 12));             // in the deck
					CpuState in = base_cpu;
					const int bank = (in.sr >> 8) & 3;
					in.bank[bank][1] = 0x55660000u | (idx & 7);
					in.bank[bank][2] = 0x77880000u | idx;
					in.xiz = rec;
					run_case(*r, in, "list card " + std::to_string(card));
				}
		}
		// card list order and pages (cards worker, wave 6): every tab, every sort
		// mode, seen / owned flags in several patterns, pages 0, 1, 0xFF, 30
		for (uint32_t a : { 0x25347Au, 0x25353Au, 0x253558u, 0x25359Eu, 0x253619u, 0x253698u, 0x25377Eu, 0x252233u, 0x253445u, 0x2533FDu,
		                    0x252626u }) {
			const Routine *r = selected(a);
			if (!r)
				continue;
			const uint16_t firsts[] = { 1, 161, 321, 385 };
			for (uint8_t tab = 0; tab < 4; ++tab)
				for (uint8_t pattern = 0; pattern < 6; ++pattern)
					for (uint8_t mode : { 0x80, 0x81, 0x82, 0x83, 0x84, 0x8F, 0x02 }) {
						if (a != 0x25347A && mode != 0x80)
							continue;
						snap_mem = base_mem;
						const uint32_t rec = 0x6100;
						poke16(snap_mem, rec + 0x44, firsts[tab]);
						poke(snap_mem, rec + 0x46, tab);
						poke(snap_mem, rec + 0x4B, mode);
						const uint8_t pages[] = { 0, 1, 0xFF, 30, 2, 0 };
						poke(snap_mem, rec + 0x47, pages[pattern]);
						for (uint16_t card = 1; card <= 424; ++card) {
							const uint32_t h = (card * 2654435761u) >> (pattern * 3 + 7);
							const bool seen = pattern == 0 ? true : pattern == 1 ? false : (h & 3) != 0;
							poke(snap_mem, 0x550E + card, uint8_t((seen ? 0x80 : 0) | (h & 3)));
							poke(snap_mem, 0x64F6 + card, uint8_t(pattern == 5 ? 0 : (h >> 2) % 5 ? 0x80 | (h & 3) : 0));
						}
						CpuState in = base_cpu;
						in.xiz = rec;
						char lb[80];
						std::snprintf(lb, sizeof(lb), "order tab %u pattern %u mode %02X", tab, pattern, mode);
						run_case(*r, in, lb);
					}
		}
		// card viewer pages (cards worker, wave 6): every card, so the AC/RE and
		// no-ability paths run too; +0x70 = the card's record as the viewer keeps it
		for (uint32_t a : { 0x24DE7Du, 0x24DFEBu }) {
			const Routine *r = selected(a);
			if (!r)
				continue;
			for (uint16_t card = 1; card <= 424; ++card) {
				snap_mem = base_mem;
				const uint32_t rec = 0x6100, ptr = 0x80000 + 4u * card;
				poke16(snap_mem, rec + 0x42, card);
				for (uint32_t i = 0; i < 4; ++i)
					poke(snap_mem, rec + 0x70 + i, rom[ptr + i]);
				CpuState in = base_cpu;
				in.xiz = rec;
				run_case(*r, in, "viewer card " + std::to_string(card));
			}
		}
		// grid cursor movement (layouts worker, wave 8): grid sizes 1-19 x 1-8,
		// positions at and past the edges, wrap bits, every direction pad state
		// (diagonals included), origins above 127 and the +0x59/+0x5A divisors
		for (uint32_t a : { 0x25100Bu, 0x25108Au, 0x25106Eu, 0x251064u, 0x2510CFu, 0x2510E3u, 0x2510FBu, 0x25110Fu }) {
			const Routine *r = selected(a);
			if (!r)
				continue;
			const uint8_t sizes[][2] = { { 1, 1 }, { 1, 5 }, { 3, 1 }, { 2, 7 }, { 17, 4 }, { 19, 4 }, { 4, 8 } };
			for (const auto &sz : sizes)
				for (uint8_t pos = 0; pos < 4; ++pos)
					for (uint8_t pad = 0; pad < 16; ++pad)
						for (uint8_t mode : { 0x00, 0x01, 0x02, 0x13 }) {
							snap_mem = base_mem;
							const uint32_t rec = 0x6100;
							const uint8_t col = pos == 0 ? 0 : pos == 1 ? uint8_t(sz[0] - 1) : pos == 2 ? uint8_t(sz[0] / 2) : 0;
							const uint8_t row = pos == 0 ? 0 : pos == 1 ? uint8_t(sz[1] - 1) : pos == 2 ? uint8_t(sz[1] / 2) : uint8_t(sz[1] - 1);
							poke(snap_mem, rec + 0x50, col);
							poke(snap_mem, rec + 0x51, row);
							poke(snap_mem, rec + 0x52, sz[0]);
							poke(snap_mem, rec + 0x53, sz[1]);
							poke(snap_mem, rec + 0x54, uint8_t(1 + pos * 3));
							poke(snap_mem, rec + 0x55, uint8_t(1 + (pos & 1)));
							poke(snap_mem, rec + 0x56, uint8_t(pos == 3 ? 0xF0 : 8 * pos));
							poke(snap_mem, rec + 0x57, uint8_t(pos == 3 ? 0x90 : 24));
							poke(snap_mem, rec + 0x58, mode);
							poke(snap_mem, rec + 0x59, uint8_t(pos));
							poke(snap_mem, rec + 0x5A, uint8_t(3 - pos));
							poke(snap_mem, 0x4FDA, pad);                                         // held
							poke(snap_mem, 0x4FDD, uint8_t(pos == 2 ? (pad & 0x0C) : pad));      // repeat
							CpuState in = base_cpu;
							const int bank = (in.sr >> 8) & 3;
							in.bank[bank][0] = uint32_t(0xAB00u | (mode & 1 ? 0xFF00u : 0)) | sz[pos & 1];  // W wrap, A count
							in.xiz = rec;
							char lb[96];
							std::snprintf(lb, sizeof(lb), "cursor %ux%u at %u,%u pad %X mode %02X", sz[0], sz[1], col, row, pad, mode);
							run_case(*r, in, lb);
						}
		}
		if (const Routine *r = selected(0x2459CC)) {
			for (uint32_t g = 0; g < 0x2F0; ++g)
				for (const auto &col : colours) {
					snap_mem = base_mem;
					CpuState in = base_cpu;
					const int bank = (in.sr >> 8) & 3;
					in.bank[bank][0] = uint32_t(col[0]) << 8 | col[1];
					in.bank[bank][1] = g;
					in.xix = 0xA800;
					run_case(*r, in, "glyph " + std::to_string(g));
				}
		}
	}
};

void usage()
{
	std::fprintf(stderr, "usage: cf2-fntest --rom PATH --input SCRIPT [--frames N] [--save PATH] [--lang ja|en]\n"
	                     "                  [--routines LIST] [--max-report K] [--stop-on-fail] [--pin-reads HEX,...] [--quiet] [--list]\n"
	                     "                  [--synthetic] [--cost-report N]\n");
}

} // namespace

int main(int argc, char **argv)
{
	std::string rom_path, input_path, save_path, list = "all";
	long frames = -1;
	bool quiet = false, list_only = false, synthetic = false;
	ngpc::Options opt;
	Tester t;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		auto next = [&]() -> std::string {
			if (i + 1 >= argc) {
				std::fprintf(stderr, "missing value for %s\n", a.c_str());
				std::exit(1);
			}
			return argv[++i];
		};
		if (a == "--rom") rom_path = next();
		else if (a == "--input") input_path = next();
		else if (a == "--frames") frames = std::atol(next().c_str());
		else if (a == "--save") save_path = next();
		else if (a == "--routines") list = next();
		else if (a == "--max-report") t.max_report = size_t(std::atol(next().c_str()));
		else if (a == "--stop-on-fail") t.stop_on_fail = true;
		else if (a == "--cost-report") t.cost_report = size_t(std::atol(next().c_str()));
		else if (a == "--quiet") quiet = true;
		else if (a == "--list") list_only = true;
		else if (a == "--synthetic") synthetic = true;
		else if (a == "--lang") opt.language = next() == "en" ? 1 : 0;
		else if (a == "--pin-reads") {
			// as ngpc-run --pin-reads: raster/RTC reads by these instructions return 0
			std::string v = next();
			for (size_t p = 0; p < v.size();) {
				const size_t q = v.find(',', p);
				opt.pin_read_pcs.push_back(uint32_t(std::strtoul(v.substr(p, q - p).c_str(), nullptr, 16)));
				p = q == std::string::npos ? v.size() : q + 1;
			}
		}
		else {
			usage();
			return 1;
		}
	}
	if (list_only) {
		for (const Routine &r : cf2::game::routines())
			std::printf("%06X  %-28s %-5s %s\n", r.addr, r.name, r.group, r.summary);
		return 0;
	}
	if (rom_path.empty()) {
		usage();
		return 1;
	}
	std::vector<const Routine *> sel;
	std::string err;
	if (!cf2::game::select_routines(list, sel, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	std::ifstream f(rom_path, std::ios::binary);
	if (!f) {
		std::fprintf(stderr, "cannot open %s\n", rom_path.c_str());
		return 1;
	}
	t.rom.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
	ngpc::InputScript script;
	if (!input_path.empty() && !script.load(input_path, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	if (frames < 0) {
		// default: the script's "# end: frame N" line plus a little
		std::ifstream in(input_path);
		std::string line;
		frames = 1200;
		while (std::getline(in, line)) {
			unsigned long n = 0;
			if (std::sscanf(line.c_str(), "# end: frame %lu", &n) == 1)
				frames = long(n) + 60;
		}
	}

	ngpc::Machine live(opt), scratch(opt);
	if (!scratch.load_rom(t.rom, &err) || !live.load_rom(t.rom, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	if (!save_path.empty() && !live.flash(0).load_dirty(save_path)) {
		std::fprintf(stderr, "cannot read save %s\n", save_path.c_str());
		return 1;
	}
	scratch.reset();
	live.reset();  // reset last: CPU log messages go to the live machine
	t.live = &live;
	t.scratch = &scratch;
	t.is_entry.assign(0x200000, 0);
	for (const Routine *r : sel) {
		t.by_addr[r->addr] = r;
		t.is_entry[r->addr - 0x200000] = 1;
		t.results[r];
	}
	live.cpu().trace_ctx = &t;
	live.cpu().trace_hook = [](void *ctx) { static_cast<Tester *>(ctx)->on_insn(); };

	long fr = 0;
	for (; fr < frames && !t.stopped; ++fr) {
		live.set_pad(script.buttons_at(uint64_t(fr)));
		live.run_frame();
		if (!quiet && (fr + 1) % 5000 == 0)
			std::fprintf(stderr, "frame %ld\n", fr + 1);
		if (live.shutdown_requested())
			break;
	}

	std::printf("cf2-fntest: %ld frames of %s%s%s\n", fr, input_path.c_str(), save_path.empty() ? "" : " with save ",
	            save_path.c_str());
	std::printf("%-8s %-28s %9s %9s %7s %12s %10s %12s\n", "addr", "routine", "entries", "passed", "failed",
	            "ROM st/entry", "ROM max", "charged/ent");
	for (const Routine *r : sel) {
		const Result &res = t.results[r];
		const double n = res.entries ? double(res.entries) : 1.0;
		std::printf("%06X   %-28s %9" PRIu64 " %9" PRIu64 " %7" PRIu64 " %12.1f %10" PRIu64 " %12.1f\n", r->addr,
		            r->name, res.entries, res.passed, res.failed, double(res.rom_states) / n, res.rom_states_max,
		            double(res.charged) / n);
	}
	for (const Routine *r : sel) {
		const Result &res = t.results[r];
		if (res.costs.empty())
			continue;
		std::printf("largest charge errors of %s:\n", r->name);
		for (const auto &c : res.costs)
			std::printf("  %s\n", c.second.c_str());
	}
	for (const Routine *r : sel) {
		const Result &res = t.results[r];
		if (res.reports.empty())
			continue;
		std::printf("failures of %s (%06X), first %zu:\n", r->name, r->addr, res.reports.size());
		for (const std::string &rep : res.reports)
			std::printf("%s", rep.c_str());
	}
	if (synthetic) {
		t.run_synthetic(sel);
		std::printf("synthetic cases (from the first text.draw_text entry):\n");
		for (const Routine *r : sel) {
			const Result &res = t.synthetic[r];
			if (res.entries)
				std::printf("%06X   %-28s %9" PRIu64 " %9" PRIu64 " %7" PRIu64 "\n", r->addr, r->name, res.entries, res.passed,
				            res.failed);
		}
		for (const Routine *r : sel) {
			const Result &res = t.synthetic[r];
			if (res.reports.empty())
				continue;
			std::printf("synthetic failures of %s (%06X), first %zu:\n", r->name, r->addr, res.reports.size());
			for (const std::string &rep : res.reports)
				std::printf("%s", rep.c_str());
		}
	}
	std::printf(t.any_fail ? "RESULT: MISMATCH\n" : "RESULT: all entries match\n");
	return t.any_fail ? 3 : 0;
}
