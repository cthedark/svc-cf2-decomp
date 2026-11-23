// SPDX-License-Identifier: MIT
// cf2-verify: lockstep check of recompiled code against the interpreter.
//
//   cf2-verify --rom PATH [--frames N] [--input SCRIPT] [--save PATH] [--lang ja|en]
//              [--top K] [--bench] [--write-entries PATH] [--max-depth N] [--quiet]
//
// Runs two machines from the same reset: one interprets, one runs the generated
// code. After every frame it compares all CPU registers and interpreter state,
// the cycle budget, work RAM, Z80 RAM, custom I/O, K2GE registers and VRAM, the
// finished frame and the flash chips, and stops at the first difference with the
// frame, both PCs and the differing bytes.
// --save PATH starts both machines from that cart flash save (read only; never written).
// --bench runs the recompiled machine alone (no comparison) to time it.
// --write-entries PATH lists the ROM addresses where the interpreter had to take
//   over (code missing from the function list), in the config/functions.txt format,
//   for cf2-recomp --functions (CMake: -DCF2_EXTRA_FUNCTIONS=PATH).
// --max-depth N unwinds the C++ stack whenever calls nest deeper than N (default
//   4096), to exercise the unwind-to-trampoline path.
// Exit code: 0 = lockstep for all frames, 1 = usage/IO error, 3 = mismatch.
#include "../../ngpc/input_script.h"
#include "../../ngpc/machine.h"
#include "dasm900.h"
#include "rt.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

extern const cf2rt::GenTable cf2_gen_table;

namespace {

std::string disasm_one(const ngpc::Machine &m, uint32_t pc)
{
	static tlcs900_disassembler dis;
	util::disasm_interface::data_buffer buf([&m](offs_t a) { return m.peek(a); });
	std::ostringstream os;
	dis.disassemble(os, pc, buf, buf);
	return os.str();
}

struct Mismatch {
	std::vector<std::string> lines;
	void add(const std::string &s) { lines.push_back(s); }
	bool any() const { return !lines.empty(); }
};

void compare_bytes(const char *what, uint32_t base, const uint8_t *a, const uint8_t *b, size_t n, Mismatch &mm)
{
	int shown = 0;
	size_t count = 0;
	for (size_t i = 0; i < n; ++i) {
		if (a[i] == b[i])
			continue;
		++count;
		if (shown < 24) {
			char buf[96];
			std::snprintf(buf, sizeof(buf), "  %s %06X: interpreter %02X, recompiled %02X", what, unsigned(base + i), a[i],
			              b[i]);
			mm.add(buf);
			++shown;
		}
	}
	if (count > size_t(shown)) {
		char buf[96];
		std::snprintf(buf, sizeof(buf), "  %s: %zu differing bytes in total", what, count);
		mm.add(buf);
	}
}

bool is_transient(const std::string &n)
{
	return n == "op" || n == "ea1" || n == "ea2" || n == "imm1" || n == "imm2" || n == "reg1" || n == "reg2";
}

Mismatch compare(ngpc::Machine &a, ngpc::Machine &b, bool skip_transient)
{
	Mismatch mm;
	std::vector<cf2rt::Field> fa, fb;
	cf2rt::cpu_fields(a.cpu(), fa);
	cf2rt::cpu_fields(b.cpu(), fb);
	for (size_t i = 0; i < fa.size(); ++i) {
		if (skip_transient && is_transient(fa[i].name))
			continue;
		if (fa[i].value != fb[i].value) {
			char buf[160];
			std::snprintf(buf, sizeof(buf), "  cpu %s: interpreter %llX, recompiled %llX", fa[i].name.c_str(),
			              (unsigned long long)fa[i].value, (unsigned long long)fb[i].value);
			mm.add(buf);
		}
	}
	compare_bytes("work RAM", 0x4000, a.ram().data(), b.ram().data(), 0x3000, mm);
	compare_bytes("Z80 RAM", 0x7000, a.ram().data() + 0x3000, b.ram().data() + 0x3000, 0x1000, mm);
	uint8_t ioa[0x40], iob[0x40];
	for (uint32_t i = 0; i < 0x40; ++i) {
		ioa[i] = a.peek(0x80 + i);
		iob[i] = b.peek(0x80 + i);
	}
	compare_bytes("I/O", 0x80, ioa, iob, 0x40, mm);
	compare_bytes("K2GE", 0x8000, a.video().vram.data(), b.video().vram.data(), 0x4000, mm);
	if (std::memcmp(a.framebuffer(), b.framebuffer(), sizeof(uint32_t) * ngpc::kScreenW * ngpc::kScreenH) != 0)
		mm.add("  frame pixels differ");
	if (a.z80_running() != b.z80_running() || a.z80_pc() != b.z80_pc()) {
		char buf[96];
		std::snprintf(buf, sizeof(buf), "  Z80: interpreter run=%d pc=%04X, recompiled run=%d pc=%04X", a.z80_running(),
		              a.z80_pc(), b.z80_running(), b.z80_pc());
		mm.add(buf);
	}
	for (int chip = 0; chip < 2; ++chip) {
		auto &x = a.flash(chip), &y = b.flash(chip);
		if (x.erase_count != y.erase_count || x.program_count != y.program_count || x.state() != y.state() ||
		    x.data() != y.data()) {
			mm.add("  flash chip " + std::to_string(chip) + " differs");
		}
	}
	if (a.shutdown_requested() != b.shutdown_requested())
		mm.add("  shutdown flag differs");
	return mm;
}

void usage()
{
	std::fprintf(stderr, "usage: cf2-verify --rom PATH [--frames N] [--input SCRIPT] [--save PATH] [--lang ja|en] [--top K] [--bench] [--write-entries PATH] [--max-depth N] [--quiet]\n");
}

} // namespace

int main(int argc, char **argv)
{
	std::string rom_path, input_path, entries_path, save_path;
	long frames = 1200, top = 12, max_depth = 0;
	bool bench = false, quiet = false;
	ngpc::Options opt;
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
		else if (a == "--frames") frames = std::atol(next().c_str());
		else if (a == "--input") input_path = next();
		else if (a == "--save") save_path = next();
		else if (a == "--top") top = std::atol(next().c_str());
		else if (a == "--bench") bench = true;
		else if (a == "--write-entries") entries_path = next();
		else if (a == "--max-depth") max_depth = std::atol(next().c_str());
		else if (a == "--quiet") quiet = true;
		else if (a == "--lang") opt.language = next() == "en" ? 1 : 0;
		else {
			usage();
			return 1;
		}
	}
	if (rom_path.empty()) {
		usage();
		return 1;
	}
	std::ifstream f(rom_path, std::ios::binary);
	if (!f) {
		std::fprintf(stderr, "cannot open %s\n", rom_path.c_str());
		return 1;
	}
	std::vector<uint8_t> rom((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	ngpc::InputScript script;
	std::string err;
	if (!input_path.empty() && !script.load(input_path, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}

	ngpc::Machine interp(opt), native(opt);
	if (!interp.load_rom(rom, &err) || !native.load_rom(rom, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	if (!save_path.empty() && (!interp.flash(0).load_dirty(save_path) || !native.flash(0).load_dirty(save_path))) {
		std::fprintf(stderr, "cannot read save %s\n", save_path.c_str());
		return 1;
	}
	interp.reset();
	native.reset();
	cf2rt::Runtime rt(cf2_gen_table);
	if (max_depth > 0)
		rt.max_depth = int(max_depth);
	if (!rt.attach(native.cpu(), &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	// Machine::reset() installs the CPU log sink for the machine reset last; logs
	// from both CPUs go to `native`, which is only used for diagnostics.

	if (cf2_gen_table.readable)
		std::printf("readable build: lifted instructions do not keep the per-instruction operand latches "
		            "(op/ea/imm/reg), so those are not compared; everything else is\n");
	using clock = std::chrono::steady_clock;
	double t_interp = 0, t_native = 0;
	long frame = 0;
	int rc = 0;
	for (; frame < frames; ++frame) {
		const uint8_t pad = script.buttons_at(uint64_t(frame));
		if (!bench) {
			interp.set_pad(pad);
			const auto t0 = clock::now();
			interp.run_frame();
			t_interp += std::chrono::duration<double>(clock::now() - t0).count();
		}
		native.set_pad(pad);
		const auto t1 = clock::now();
		native.run_frame();
		t_native += std::chrono::duration<double>(clock::now() - t1).count();
		if (bench)
			continue;
		const Mismatch mm = compare(interp, native, cf2_gen_table.readable);
		if (mm.any()) {
			std::printf("MISMATCH after frame %ld (0-based; %ld frames in lockstep)\n", frame, frame);
			std::printf("  interpreter PC %06X  %s\n", interp.cpu().pc(), disasm_one(interp, interp.cpu().pc()).c_str());
			std::printf("  recompiled  PC %06X  %s\n", native.cpu().pc(), disasm_one(native, native.cpu().pc()).c_str());
			std::printf("  last instruction: interpreter %06X, recompiled %06X\n", interp.cpu().insn_pc(),
			            native.cpu().insn_pc());
			for (const auto &l : mm.lines)
				std::printf("%s\n", l.c_str());
			rc = 3;
			++frame;
			break;
		}
		if (!quiet && (frame + 1) % 300 == 0)
			std::fprintf(stderr, "frame %ld: lockstep\n", frame + 1);
	}

	const cf2rt::Stats &s = rt.stats();
	const double total = double(s.native + s.interp);
	if (rc == 0 && !bench)
		std::printf("LOCKSTEP OK: %ld frames, recompiled == interpreter after every frame\n", frame);
	else if (bench)
		std::printf("bench: %ld frames of recompiled code\n", frame);
	std::printf("instructions: native %llu (%.3f%%), interpreter fallback %llu (%.3f%%), halted steps %llu\n",
	            (unsigned long long)s.native, total ? 100.0 * double(s.native) / total : 0.0,
	            (unsigned long long)s.interp, total ? 100.0 * double(s.interp) / total : 0.0,
	            (unsigned long long)s.interp_halted);
	std::printf("interrupts %llu, calls %llu, interpreter entries %llu, unwinds %llu\n", (unsigned long long)s.irqs,
	            (unsigned long long)s.calls, (unsigned long long)s.fallback_entries, (unsigned long long)s.unwinds);
	if (cf2_gen_table.readable)
		std::printf("fast blocks run %llu (%llu instructions, %.2f%% of native)\n", (unsigned long long)s.block_entries,
		            (unsigned long long)s.block_insns, s.native ? 100.0 * double(s.block_insns) / double(s.native) : 0.0);
	if (!bench)
		std::printf("time: interpreter %.2f s, recompiled %.2f s (%ld frames)\n", t_interp, t_native, frame);
	else
		std::printf("time: recompiled %.2f s (%ld frames, %.1f fps)\n", t_native, frame,
		            t_native > 0 ? double(frame) / t_native : 0.0);
	{
		uint64_t bios = 0, ram = 0, romc = 0;
		for (const auto &[pc, n] : rt.fallback_pcs(SIZE_MAX)) {
			if (pc >= 0xff0000) bios += n;
			else if (pc >= 0x200000) romc += n;
			else ram += n;
		}
		std::printf("interpreter fallback by region: HLE BIOS stubs %llu, RAM code %llu, cartridge ROM %llu\n",
		            (unsigned long long)bios, (unsigned long long)ram, (unsigned long long)romc);
	}
	const auto fb = rt.fallback_pcs(size_t(top));
	if (!fb.empty()) {
		std::printf("top interpreter fallback PCs:\n");
		for (const auto &[pc, n] : fb)
			std::printf("  %06X %10llu  %s\n", pc, (unsigned long long)n, disasm_one(native, pc).c_str());
	}
	if (!entries_path.empty()) {
		std::vector<std::pair<uint32_t, uint64_t>> v(rt.m_rom_fallback_entries.begin(), rt.m_rom_fallback_entries.end());
		std::sort(v.begin(), v.end());
		std::FILE *o = std::fopen(entries_path.c_str(), "w");
		if (!o) {
			std::fprintf(stderr, "cannot write %s\n", entries_path.c_str());
			return 1;
		}
		std::fprintf(o, "# ROM entry points the interpreter fallback ran (cf2-verify --write-entries).\n"
		                "# Columns: cpu_addr size name (size unknown: 0). Run: %ld frames, input %s\n",
		             frame, input_path.empty() ? "(none)" : input_path.c_str());
		for (const auto &[pc, n] : v)
			std::fprintf(o, "%06x 0 rt_%06x  # %llu entries\n", pc, pc, (unsigned long long)n);
		std::fclose(o);
		std::printf("wrote %zu ROM fallback entry points to %s\n", v.size(), entries_path.c_str());
	}
	rt.detach();
	return rc;
}
