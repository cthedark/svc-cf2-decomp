// SPDX-License-Identifier: MIT
// ngpc-run: headless NGPC runner.
//
//   ngpc-run --rom PATH --frames N [--png-every K --out DIR] [--ppm]
//            [--dump-ram DIR] [--input SCRIPT] [--wav PATH] [--save PATH]
//            [--lang ja|en] [--trace FROM:TO PATH] [--quiet]
//
// --trace FROM:TO PATH logs every instruction (PC, SR, current-bank registers)
//   executed during frames FROM..TO (0-based) to PATH.
// --png-every K writes frame_NNNNN.png (or .ppm) every K frames into --out.
// --dump-ram DIR writes ram_NNNNN.bin after every frame: CPU 0x4000-0xBFFF
//   (work RAM, Z80 shared RAM, K2GE registers/VRAM), 32 KiB.
// --save PATH loads cart flash changes from PATH if it exists and writes them back.
// Exit code: 0 = ran clean, 1 = usage/IO error, 2 = unimplemented opcode or BIOS call hit.
#include "../../ngpc/image.h"
#include "../../ngpc/input_script.h"
#include "../../ngpc/machine.h"
#include "dasm900.h"

#include <cstdio>
#include <sstream>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace fs = std::filesystem;

// Disassembles one instruction at pc (reading memory without side effects).
static std::pair<std::string, uint32_t> disasm_one(const ngpc::Machine &m, uint32_t pc)
{
	static tlcs900_disassembler dis;
	util::disasm_interface::data_buffer buf([&m](offs_t a) { return m.peek(a); });
	std::ostringstream os;
	const offs_t r = dis.disassemble(os, pc, buf, buf);
	return { os.str(), r & util::disasm_interface::LENGTHMASK };
}

static void usage()
{
	std::fprintf(stderr,
	             "usage: ngpc-run --rom PATH [--frames N] [--png-every K --out DIR] [--ppm]\n"
	             "                [--dump-ram DIR] [--input SCRIPT] [--wav PATH] [--save PATH]\n"
	             "                [--lang ja|en] [--trace FROM:TO PATH] [--quiet]\n");
}

int main(int argc, char **argv)
{
	std::string rom_path, out_dir, ram_dir, input_path, wav_path, save_path, trace_path;
	long frames = 600, png_every = 0, trace_from = 0, trace_to = -1;
	bool ppm = false, quiet = false, flash_trace = false, reg_trace = false;
	uint32_t dasm_addr = 0;
	long dasm_count = 0;
	ngpc::Options opt;

	for (int i = 1; i < argc; ++i) {
		std::string a = argv[i];
		auto next = [&]() -> std::string {
			if (i + 1 >= argc) {
				std::fprintf(stderr, "missing value for %s\n", a.c_str());
				std::exit(1);
			}
			return argv[++i];
		};
		if (a == "--rom") rom_path = next();
		else if (a == "--frames") frames = std::atol(next().c_str());
		else if (a == "--png-every") png_every = std::atol(next().c_str());
		else if (a == "--out") out_dir = next();
		else if (a == "--dump-ram") ram_dir = next();
		else if (a == "--input") input_path = next();
		else if (a == "--wav") wav_path = next();
		else if (a == "--save") save_path = next();
		else if (a == "--trace") {
			// --trace FROM:TO PATH  (0-based frame numbers, inclusive)
			const std::string r = next();
			trace_path = next();
			if (std::sscanf(r.c_str(), "%ld:%ld", &trace_from, &trace_to) != 2) {
				std::fprintf(stderr, "--trace wants FROM:TO PATH\n");
				return 1;
			}
		}
		else if (a == "--flash-trace") flash_trace = true;
		else if (a == "--reg-trace") reg_trace = true;
		else if (a == "--dasm") {
			// --dasm ADDR:COUNT (hex address) disassembles after reset and exits
			const std::string r = next();
			unsigned long addr = 0;
			if (std::sscanf(r.c_str(), "%lx:%ld", &addr, &dasm_count) != 2) {
				std::fprintf(stderr, "--dasm wants HEXADDR:COUNT\n");
				return 1;
			}
			dasm_addr = uint32_t(addr);
		}
		else if (a == "--ppm") ppm = true;
		else if (a == "--quiet") quiet = true;
		else if (a == "--lang") {
			const std::string l = next();
			opt.language = (l == "en") ? 1 : 0;
		} else if (a == "-h" || a == "--help") {
			usage();
			return 0;
		} else {
			std::fprintf(stderr, "unknown option %s\n", a.c_str());
			usage();
			return 1;
		}
	}
	if (rom_path.empty()) {
		usage();
		return 1;
	}
	if (png_every > 0 && out_dir.empty()) {
		std::fprintf(stderr, "--png-every needs --out DIR\n");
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

	opt.audio = !wav_path.empty();
	ngpc::Machine m(opt);
	if (!m.load_rom(rom, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	if (!save_path.empty() && fs::exists(save_path) && !m.flash(0).load_dirty(save_path)) {
		std::fprintf(stderr, "cannot read save %s\n", save_path.c_str());
		return 1;
	}
	m.reset();
	m.flash_trace = flash_trace;
	m.reg_trace = reg_trace;

	if (dasm_count > 0) {
		uint32_t pc = dasm_addr;
		for (long i = 0; i < dasm_count; ++i) {
			auto [text, len] = disasm_one(m, pc);
			std::printf("%06X  ", pc);
			for (uint32_t k = 0; k < 8; ++k)
				std::printf(k < len ? "%02X " : "   ", m.peek(pc + k));
			std::printf(" %s\n", text.c_str());
			pc += len ? len : 1;
		}
		return 0;
	}

	if (!out_dir.empty())
		fs::create_directories(out_dir);
	if (!ram_dir.empty())
		fs::create_directories(ram_dir);

	struct Trace { std::FILE *f = nullptr; ngpc::Machine *m = nullptr; } trace;
	trace.m = &m;
	if (!trace_path.empty()) {
		trace.f = std::fopen(trace_path.c_str(), "w");
		if (!trace.f) {
			std::fprintf(stderr, "cannot write %s\n", trace_path.c_str());
			return 1;
		}
	}
	auto trace_fn = [](void *ctx) {
		auto *t = static_cast<Trace *>(ctx);
		ngpc::Cpu &c = t->m->cpu();
		const int b = c.regbank();
		std::fprintf(t->f, "%llu %06X %-28s sr=%04X wa=%08X bc=%08X de=%08X hl=%08X ix=%08X iy=%08X iz=%08X sp=%08X\n",
		             static_cast<unsigned long long>(t->m->frame_number()), c.insn_pc(),
		             disasm_one(*t->m, c.insn_pc()).first.c_str(), c.sr(), c.xwa(b), c.xbc(b), c.xde(b), c.xhl(b),
		             c.xix(), c.xiy(), c.xiz(), c.xsp());
	};

	long ran = 0;
	for (long fr = 0; fr < frames; ++fr) {
		if (trace.f) {
			const bool on = fr >= trace_from && fr <= trace_to;
			m.cpu().trace_hook = on ? +trace_fn : nullptr;
			m.cpu().trace_ctx = &trace;
		}
		m.set_pad(script.buttons_at(uint64_t(fr)));
		m.run_frame();
		++ran;
		char name[64];
		if (png_every > 0 && ((fr + 1) % png_every == 0 || fr + 1 == frames)) {
			std::snprintf(name, sizeof(name), ppm ? "frame_%05ld.ppm" : "frame_%05ld.png", fr + 1);
			const std::string p = (fs::path(out_dir) / name).string();
			const bool ok = ppm ? ngpc::write_ppm(p, m.framebuffer(), ngpc::kScreenW, ngpc::kScreenH)
			                    : ngpc::write_png(p, m.framebuffer(), ngpc::kScreenW, ngpc::kScreenH);
			if (!ok) {
				std::fprintf(stderr, "cannot write %s\n", p.c_str());
				return 1;
			}
		}
		if (!ram_dir.empty()) {
			std::snprintf(name, sizeof(name), "ram_%05ld.bin", fr + 1);
			std::ofstream o(fs::path(ram_dir) / name, std::ios::binary);
			for (uint32_t a = 0x4000; a < 0xc000; ++a) {
				const char b = char(m.peek(a));
				o.write(&b, 1);
			}
		}
		if (m.shutdown_requested())
			break;
	}

	if (!wav_path.empty()) {
		auto &au = m.audio();
		ngpc::write_wav(wav_path, au.data(), au.size() / 2, opt.audio_rate);
	}
	if (!save_path.empty()) {
		bool dirty = false;
		for (bool d : m.flash(0).dirty_blocks())
			dirty |= d;
		if (dirty)
			m.flash(0).save_dirty(save_path);
	}

	if (!quiet) {
		std::printf("frames run: %ld%s\n", ran, m.shutdown_requested() ? " (stopped: BIOS SHUTDOWN)" : "");
		std::printf("final PC: %06X  SR: %04X  XSP: %06X\n", m.cpu().pc(), m.cpu().sr(), m.cpu().xsp());
		std::printf("BIOS calls:\n");
		for (auto &[n, count] : m.bios_calls())
			std::printf("  0x%02X x%llu\n", n, static_cast<unsigned long long>(count));
		std::printf("flash: %u block erases, %u bytes programmed\n", m.flash(0).erase_count, m.flash(0).program_count);
		std::printf("sound: Z80 %s (pc %04X), %llu starts, %llu Z80 IRQs, PSG writes %llu (Z80) %llu (main), %llu INT5, %llu TO3 edges\n",
		            m.z80_running() ? "running" : "stopped", m.z80_pc(),
		            (unsigned long long)m.stats.z80_starts, (unsigned long long)m.stats.z80_irqs,
		            (unsigned long long)m.stats.psg_writes_z80, (unsigned long long)m.stats.psg_writes_main,
		            (unsigned long long)m.stats.int5_requests, (unsigned long long)m.stats.to3_edges);
		std::printf("log (%zu distinct):\n", m.log().size());
		for (auto &e : m.log())
			std::printf("  [frame %llu, x%llu] %s\n", static_cast<unsigned long long>(e.first_frame),
			            static_cast<unsigned long long>(e.count), e.text.c_str());
	}
	return m.problem_count() ? 2 : 0;
}
