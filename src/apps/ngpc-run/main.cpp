// SPDX-License-Identifier: MIT
// ngpc-run: headless NGPC runner.
//
//   ngpc-run --rom PATH --frames N [--png-every K --out DIR] [--ppm]
//            [--dump-ram DIR] [--input SCRIPT] [--wav PATH] [--save PATH]
//            [--lang ja|en] [--trace FROM:TO PATH] [--coverage PATH] [--quiet]
//
// --trace FROM:TO PATH logs every instruction (PC, SR, current-bank registers)
//   executed during frames FROM..TO (0-based) to PATH.
// --coverage PATH writes every executed instruction start and every call/jump/
//   interrupt-handler target reached, deduplicated (format: src/ngpc/coverage.h,
//   read by tools/coverage_diff.py).
// --oracle-dump DIR writes, at each VBlank start (where Mednafen ends a frame):
//   DIR/ram.bin (0x4000-0x6FFF appended per frame), DIR/video.txt (frame number and
//   FNV-1a 64 of the RGB24 picture), DIR/f_NNNNN.rgb raw RGB24 pictures for frames
//   picked by --rgb-every K and/or --rgb-from N --rgb-to M (1-based), and at the end
//   DIR/flash.bin (cart 0x3F8000-0x3FFFFF). Same layout as work/oracle/run_cvs.sh.
//   Also DIR/tickpad.txt: per frame, the game's frame counter (word at 0x4FFA) and
//   the pad written at that VBlank, for driving the oracle by game tick (CVS_TICKPAD).
// --pin-reads HEX[,HEX...] makes raster/RTC reads by instructions at these
//   addresses return 0 (oracle comparisons; see docs/notes-coverage.md).
// --png-every K writes frame_NNNNN.png (or .ppm) every K frames into --out.
// --dump-ram DIR writes ram_NNNNN.bin after every frame: CPU 0x4000-0xBFFF
//   (work RAM, Z80 shared RAM, K2GE registers/VRAM), 32 KiB.
// --save PATH loads cart flash changes from PATH if it exists and writes them back.
// --bot SPEC lets an input provider (src/bot/bot.h) choose the pad each frame from
//   the emulated memory; --bot-log PATH is its log, --record PATH writes the pads
//   it chose as an input script (they replay only under the same machine timing).
// Exit code: 0 = ran clean, 1 = usage/IO error, 2 = unimplemented opcode or BIOS call hit.
#include "../../bot/bot.h"
#include "../../ngpc/coverage.h"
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
#include <memory>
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
	             "                [--lang ja|en] [--trace FROM:TO PATH] [--coverage PATH] [--quiet]\n"
	             "                [--oracle-dump DIR [--rgb-every K] [--rgb-from N --rgb-to M]] [--pin-reads HEX,...]\n");
}

int main(int argc, char **argv)
{
	std::string rom_path, out_dir, ram_dir, input_path, wav_path, save_path, trace_path, coverage_path, oracle_dir;
	std::string bot_spec, bot_log_path, record_path;
	long rgb_every = 0, rgb_from = -1, rgb_to = -1;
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
		else if (a == "--coverage") coverage_path = next();
		else if (a == "--bot") bot_spec = next();
		else if (a == "--bot-log") bot_log_path = next();
		else if (a == "--record") record_path = next();
		else if (a == "--oracle-dump") oracle_dir = next();
		else if (a == "--psg-gain") opt.psg_gain = std::strtof(next().c_str(), nullptr);
		else if (a == "--dac-gain") opt.dac_gain = std::strtof(next().c_str(), nullptr);
		else if (a == "--pin-reads") {
			// --pin-reads HEX[,HEX...]: see Options::pin_read_pcs
			std::stringstream ss(next());
			std::string tok;
			while (std::getline(ss, tok, ','))
				opt.pin_read_pcs.push_back(uint32_t(std::strtoul(tok.c_str(), nullptr, 16)));
		}
		else if (a == "--rgb-every") rgb_every = std::atol(next().c_str());
		else if (a == "--rgb-from") rgb_from = std::atol(next().c_str());
		else if (a == "--rgb-to") rgb_to = std::atol(next().c_str());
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

	std::unique_ptr<ngpc::Coverage> cov;
	if (!coverage_path.empty()) {
		cov = std::make_unique<ngpc::Coverage>([&m](uint32_t pc) {
			auto [text, len] = disasm_one(m, pc);
			ngpc::Coverage::Decoded d;
			d.len = uint8_t(len ? len : 1);
			d.kind = ngpc::Coverage::classify(text);
			return d;
		});
		cov->root = m.cpu().pc();
	}

	struct Trace {
		std::FILE *f = nullptr;
		bool on = false;
		ngpc::Machine *m = nullptr;
		ngpc::Coverage *cov = nullptr;
	} trace;
	trace.m = &m;
	trace.cov = cov.get();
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
		if (t->cov)
			t->cov->step(c.insn_pc(), c.xsp(), t->m->frame_number());
		if (!t->on)
			return;
		const int b = c.regbank();
		std::fprintf(t->f, "%llu %06X %-28s sr=%04X wa=%08X bc=%08X de=%08X hl=%08X ix=%08X iy=%08X iz=%08X sp=%08X\n",
		             static_cast<unsigned long long>(t->m->frame_number()), c.insn_pc(),
		             disasm_one(*t->m, c.insn_pc()).first.c_str(), c.sr(), c.xwa(b), c.xbc(b), c.xde(b), c.xhl(b),
		             c.xix(), c.xiy(), c.xiz(), c.xsp());
	};
	m.cpu().trace_ctx = &trace;

	// --bot: the input provider and the recording of what it pressed.
	std::unique_ptr<cf2bot::Bot> bot;
	std::FILE *bot_log = nullptr;
	cf2bot::ScriptRecorder recorder;
	const cf2bot::Memory bot_mem([&m](uint32_t a) { return m.peek(a); });
	if (!bot_spec.empty()) {
		if (!bot_log_path.empty() && !(bot_log = std::fopen(bot_log_path.c_str(), "w"))) {
			std::fprintf(stderr, "cannot write %s\n", bot_log_path.c_str());
			return 1;
		}
		bot = cf2bot::make_bot(bot_spec, bot_log, &err);
		if (!bot) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
	}
	if (!record_path.empty() &&
	    !recorder.open(record_path, "recorded by ngpc-run" + (bot_spec.empty() ? std::string() : " --bot " + bot_spec) +
	                                    (input_path.empty() ? std::string() : " --input " + input_path))) {
		std::fprintf(stderr, "cannot write %s\n", record_path.c_str());
		return 1;
	}
	uint8_t cur_pad = 0;

	// --oracle-dump: the same files work/oracle/run_cvs.sh makes Mednafen write.
	std::FILE *dump_ram = nullptr, *dump_video = nullptr, *dump_tickpad = nullptr;
	if (!oracle_dir.empty()) {
		fs::create_directories(oracle_dir);
		dump_ram = std::fopen((fs::path(oracle_dir) / "ram.bin").string().c_str(), "wb");
		dump_video = std::fopen((fs::path(oracle_dir) / "video.txt").string().c_str(), "w");
		dump_tickpad = std::fopen((fs::path(oracle_dir) / "tickpad.txt").string().c_str(), "w");
		if (!dump_ram || !dump_video || !dump_tickpad) {
			std::fprintf(stderr, "cannot write in %s\n", oracle_dir.c_str());
			return 1;
		}
		m.on_vblank_start = [&]() {
			const uint64_t n = m.frame_number() + 1;
			uint8_t buf[0x3000];
			for (uint32_t a = 0; a < sizeof(buf); ++a)
				buf[a] = m.peek(0x4000 + a);
			std::fwrite(buf, 1, sizeof(buf), dump_ram);
			std::fprintf(dump_tickpad, "%u %02X\n", unsigned(buf[0xffa] | (buf[0xffb] << 8)), unsigned(cur_pad));
			std::vector<uint8_t> rgb(size_t(ngpc::kScreenW) * ngpc::kScreenH * 3);
			const uint32_t *fb = m.framebuffer();
			for (size_t i = 0; i < size_t(ngpc::kScreenW) * ngpc::kScreenH; ++i) {
				rgb[i * 3] = uint8_t(fb[i] >> 16);
				rgb[i * 3 + 1] = uint8_t(fb[i] >> 8);
				rgb[i * 3 + 2] = uint8_t(fb[i]);
			}
			uint64_t h = 0xcbf29ce484222325ULL;
			for (uint8_t c : rgb) {
				h ^= c;
				h *= 0x100000001b3ULL;
			}
			std::fprintf(dump_video, "%llu %016llx\n", static_cast<unsigned long long>(n), static_cast<unsigned long long>(h));
			const bool want = (rgb_every > 0 && n % uint64_t(rgb_every) == 0) ||
			                  (rgb_from >= 0 && long(n) >= rgb_from && long(n) <= rgb_to);
			if (want) {
				char name[64];
				std::snprintf(name, sizeof(name), "f_%05llu.rgb", static_cast<unsigned long long>(n));
				std::ofstream o(fs::path(oracle_dir) / name, std::ios::binary);
				o.write(reinterpret_cast<const char *>(rgb.data()), std::streamsize(rgb.size()));
			}
		};
	}

	long ran = 0;
	for (long fr = 0; fr < frames; ++fr) {
		trace.on = trace.f && fr >= trace_from && fr <= trace_to;
		m.cpu().trace_hook = (trace.on || trace.cov) ? +trace_fn : nullptr;
		cur_pad = script.buttons_at(uint64_t(fr));
		if (bot)
			cur_pad = bot->next(bot_mem, uint64_t(fr), cur_pad);
		recorder.frame(uint64_t(fr), cur_pad);
		m.set_pad(cur_pad);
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
		if (m.shutdown_requested() || (bot && bot->done()))
			break;
	}
	recorder.close(uint64_t(ran));
	if (bot) {
		const std::string r = bot->report();
		if (!r.empty())
			std::printf("%s", r.c_str());
		if (bot_log)
			std::fclose(bot_log);
	}

	if (dump_ram) {
		std::fclose(dump_ram);
		std::fclose(dump_video);
		std::fclose(dump_tickpad);
		std::ofstream o(fs::path(oracle_dir) / "flash.bin", std::ios::binary);
		for (uint32_t a = 0x3f8000; a < 0x400000; ++a) {
			const char b = char(m.peek(a));
			o.write(&b, 1);
		}
	}
	if (cov) {
		char hdr[160];
		std::snprintf(hdr, sizeof(hdr), "frames %ld input %s", ran, input_path.empty() ? "-" : input_path.c_str());
		if (!cov->write(coverage_path, hdr)) {
			std::fprintf(stderr, "cannot write %s\n", coverage_path.c_str());
			return 1;
		}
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
