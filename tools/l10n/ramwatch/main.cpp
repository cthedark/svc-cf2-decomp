// SPDX-License-Identifier: MIT
// cf2-l10n-ramwatch: finds the code that writes the RAM strings the game draws
// (player/opponent names, the text buffers at 0x64D0 and 0x6510), for the
// translation work (docs/notes-l10n.md, "Strings in RAM").
//
//   cf2-l10n-ramwatch --rom PATH --input SCRIPT [--save PATH] [--frames N]
//                     [--range LO-HI ...] [--per-pc N] [--regs-at PC ...]
//
// Runs SCRIPT on the interpreter. After every instruction it compares the
// watched RAM ranges (default 0x42C0-0x42CF, 0x64D0-0x652F) with their previous
// contents; each change is reported once per (pc, address) with the frame, the
// bytes now in the range and the caller (the return address on the stack).
// At every entry of draw_text / draw_plain / draw_name with a RAM source it
// prints the source's bytes too, so a writer can be matched to what is shown.
#include "ngpc/input_script.h"
#include "ngpc/machine.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace {

struct Range {
	uint32_t lo, hi;  // inclusive
	std::vector<uint8_t> shadow;
};

struct Watch {
	ngpc::Machine *m = nullptr;
	uint64_t frame = 0;
	std::vector<Range> ranges;
	std::map<std::pair<uint32_t, uint32_t>, int> seen;  // (pc, addr) -> times reported
	std::map<std::pair<uint32_t, uint32_t>, int> draws;  // (routine, src) -> times reported
	int per_pc = 4;
	uint32_t last_pc = 0;
	std::vector<uint32_t> regs_at;  // --regs-at: print the registers when these PCs run

	uint32_t rd32(uint32_t a) const
	{
		return uint32_t(m->peek(a)) | uint32_t(m->peek(a + 1)) << 8 | uint32_t(m->peek(a + 2)) << 16 |
		       uint32_t(m->peek(a + 3)) << 24;
	}

	void dump(uint32_t lo, int n) const
	{
		for (int i = 0; i < n; ++i)
			std::printf(" %02X", m->peek(lo + uint32_t(i)));
	}

	void on_insn()
	{
		ngpc::Cpu &c = m->cpu();
		const uint32_t pc = c.insn_pc();
		// Changes made by the instruction that ran before this one.
		for (Range &r : ranges)
			for (uint32_t a = r.lo; a <= r.hi; ++a) {
				const uint8_t v = m->peek(a);
				uint8_t &s = r.shadow[a - r.lo];
				if (v == s)
					continue;
				s = v;
				int &n = seen[{ last_pc, a }];
				if (n++ >= per_pc)
					continue;
				std::printf("write  frame %6llu pc %06X addr %04X = %02X  caller %06X  range:",
				            (unsigned long long)frame, last_pc, a, v, rd32(c.xsp()) & 0xFFFFFF);
				dump(r.lo, int(r.hi - r.lo + 1) > 24 ? 24 : int(r.hi - r.lo + 1));
				std::printf("\n");
			}
		last_pc = pc;
		const int bank = (c.sr() >> 8) & 3;
		for (uint32_t at : regs_at)
			if (pc == at) {
				int &n = seen[{ pc, 0xFFFFFFFF }];
				if (n++ < per_pc)
					std::printf("regs   frame %6llu pc %06X XWA %08X XBC %08X XDE %08X XHL %08X XIX %08X XIY %08X "
					            "XIZ %08X caller %06X\n",
					            (unsigned long long)frame, pc, c.xwa(bank), c.xbc(bank), c.xde(bank), c.xhl(bank),
					            c.xix(), c.xiy(), c.xiz(), rd32(c.xsp()) & 0xFFFFFF);
			}
		uint32_t src = 0;
		const char *name = nullptr;
		if (pc == 0x205FE2 || pc == 0x206425) {
			src = c.xde(bank) & 0xFFFFFF;
			name = pc == 0x205FE2 ? "draw_text" : "draw_plain";
		} else if (pc == 0x206589) {
			src = c.xiz() & 0xFFFFFF;
			name = "draw_name";
		}
		if (name && src < 0x200000) {
			int &n = draws[{ pc, src }];
			if (n++ < per_pc) {
				std::printf("draw   frame %6llu %s src %04X caller %06X bytes:", (unsigned long long)frame, name, src,
				            rd32(c.xsp()) & 0xFFFFFF);
				dump(src, 16);
				std::printf("\n");
			}
		}
	}
};

} // namespace

int main(int argc, char **argv)
{
	std::string rom_path, input_path, save_path;
	long frames = -1;
	Watch w;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--rom" && i + 1 < argc) rom_path = argv[++i];
		else if (a == "--input" && i + 1 < argc) input_path = argv[++i];
		else if (a == "--save" && i + 1 < argc) save_path = argv[++i];
		else if (a == "--frames" && i + 1 < argc) frames = std::atol(argv[++i]);
		else if (a == "--per-pc" && i + 1 < argc) w.per_pc = std::atoi(argv[++i]);
		else if (a == "--regs-at" && i + 1 < argc) w.regs_at.push_back(uint32_t(std::strtoul(argv[++i], nullptr, 16)));
		else if (a == "--range" && i + 1 < argc) {
			unsigned lo = 0, hi = 0;
			if (std::sscanf(argv[++i], "%x-%x", &lo, &hi) != 2 || hi < lo) {
				std::fprintf(stderr, "--range LO-HI (hex)\n");
				return 1;
			}
			w.ranges.push_back({ lo, hi, {} });
		} else {
			std::fprintf(stderr, "usage: cf2-l10n-ramwatch --rom PATH --input SCRIPT [--save PATH] [--frames N] "
			                     "[--range LO-HI ...] [--per-pc N] [--regs-at PC ...]\n");
			return 1;
		}
	}
	if (rom_path.empty() || input_path.empty()) {
		std::fprintf(stderr, "--rom and --input are required\n");
		return 1;
	}
	if (w.ranges.empty())
		w.ranges = { { 0x42C0, 0x42CF, {} }, { 0x64D0, 0x652F, {} } };
	std::ifstream f(rom_path, std::ios::binary);
	if (!f) {
		std::fprintf(stderr, "cannot open %s\n", rom_path.c_str());
		return 1;
	}
	std::vector<uint8_t> rom((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	std::string err;
	ngpc::InputScript script;
	if (!script.load(input_path, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	if (frames < 0) {
		std::ifstream in(input_path);
		std::string line;
		frames = 1200;
		while (std::getline(in, line)) {
			unsigned long n = 0;
			if (std::sscanf(line.c_str(), "# end: frame %lu", &n) == 1)
				frames = long(n) + 60;
		}
	}
	ngpc::Machine m;
	if (!m.load_rom(rom, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	if (!save_path.empty() && !m.flash(0).load_dirty(save_path)) {
		std::fprintf(stderr, "cannot read save %s\n", save_path.c_str());
		return 1;
	}
	m.reset();
	w.m = &m;
	for (Range &r : w.ranges) {
		r.shadow.resize(r.hi - r.lo + 1);
		for (uint32_t a = r.lo; a <= r.hi; ++a)
			r.shadow[a - r.lo] = m.peek(a);
	}
	m.cpu().trace_ctx = &w;
	m.cpu().trace_hook = [](void *ctx) { static_cast<Watch *>(ctx)->on_insn(); };
	for (long fr = 0; fr < frames && !m.shutdown_requested(); ++fr) {
		w.frame = uint64_t(fr);
		m.set_pad(script.buttons_at(uint64_t(fr)));
		m.run_frame();
	}
	return 0;
}
