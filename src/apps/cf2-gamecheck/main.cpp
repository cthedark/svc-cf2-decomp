// SPDX-License-Identifier: MIT
// cf2-gamecheck: game-level check of readable game code (src/game/).
//
//   cf2-gamecheck --rom PATH --input SCRIPT [--save PATH] [--game LIST] [--poison]
//                 [--frames N] [--lang ja|en] [--png DIR] [--max-report K] [--layout FILE] [--quiet]
//
// Hand-written routines are not cycle-exact, so with them the game cannot stay in
// lockstep with the interpreter. What must stay the same is the game: what it
// shows and what it keeps in RAM at each step of its logic. This tool runs two
// recompiled machines side by side:
//   A (reference): generated code only, the script as written (keyed by frame);
//   B (checked):   the same, with the game routines LIST installed (--poison:
//                  their unused register bits randomised), and the pad keyed
//                  to the game's own frame counter (word 0x4FFA): at each
//                  VBlank, B gets the pad A had at the VBlank where A's main
//                  loop was released for the same tick.
// In both, the six raster/RTC reads that seed the random numbers return 0
// (docs/notes-coverage.md), so the cards dealt depend on the game ticks only,
// not on CPU time. At the first VBlank of every tick where the main loop is
// idle (0x4FCB = 0xFF), it compares work RAM 0x4000-0x6FFF, K2GE 0x8000-0xBFFF
// and the picture; at the end, the save flash 0x3F8000-0x3FFFFF. Timing-only
// bytes are not compared: the dead stack below SP and the DAC sample player's
// pointer/count (0x6E8C-0x6E91), see docs/notes-game.md.
// The "# NAME: frame F" marks of the script are reported by tick, and with
// --png DIR both pictures at each mark are written.
// Ticks are counted without wrapping (the counter is 16 bits; bot scripts run
// longer). --layout FILE gives B a layout table (src/game/layout.h): the game
// should go on the same while the picture shows the new layout.
// Exit code: 0 = same at every compared tick, 1 = usage/IO error, 3 = difference.
#include "../../ngpc/image.h"
#include "../../ngpc/input_script.h"
#include "../../ngpc/machine.h"
#include "game/layout.h"
#include "override.h"
#include "rt.h"

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;
extern const cf2rt::GenTable cf2_gen_table;

namespace {

const std::vector<uint32_t> kRandomReads = { 0x2006E3, 0x2006E7, 0x200712, 0x200716, 0x20293F, 0x202945 };

// The game's tick counter (word 0x4FFA) wraps at 65,536; scripts run longer
// (bot_story: 300,000 frames), so each side counts ticks without wrapping.
struct TickClock {
	bool started = false;
	uint16_t prev = 0;
	int64_t ticks = 0;
	int64_t update(uint16_t raw)
	{
		if (started)
			ticks += int16_t(uint16_t(raw - prev));
		else
			ticks = raw;
		started = true;
		prev = raw;
		return ticks;
	}
};

struct Sample {
	int64_t tick = 0;
	uint64_t frame = 0;
	uint32_t sp = 0, pc = 0;
	std::vector<uint8_t> ram;   // 0x4000-0x6FFF
	std::vector<uint8_t> vram;  // 0x8000-0xBFFF
	std::vector<uint32_t> picture;
};

struct Side {
	const char *name;
	ngpc::Machine *m = nullptr;
	std::deque<Sample> samples;
	int64_t last_tick = -1;  // last idle tick sampled
	uint64_t idle_vblanks = 0, busy_vblanks = 0;
	TickClock clock;
	std::vector<std::pair<uint64_t, int64_t>> busy;  // (frame, tick) of the first busy VBlanks
};

uint16_t tick_of(ngpc::Machine &m) { return uint16_t(m.ram()[0xffa] | (m.ram()[0xffb] << 8)); }
bool idle(ngpc::Machine &m) { return m.ram()[0xfcb] == 0xff; }

void sample(Side &s)
{
	ngpc::Machine &m = *s.m;
	const int64_t t = s.clock.update(tick_of(m));
	if (!idle(m)) {
		++s.busy_vblanks;
		if (s.busy.size() < 40)
			s.busy.emplace_back(m.frame_number(), t);
		return;
	}
	++s.idle_vblanks;
	if (t == s.last_tick)
		return;
	s.last_tick = t;
	Sample x;
	x.tick = t;
	x.frame = m.frame_number();
	x.sp = m.cpu().xsp();
	x.pc = m.cpu().pc();
	x.ram.assign(m.ram().begin(), m.ram().begin() + 0x3000);
	x.vram.assign(m.video().vram.begin(), m.video().vram.end());
	// the picture finished at this VBlank (line 151 drawn)
	x.picture.assign(m.framebuffer(), m.framebuffer() + ngpc::kScreenW * ngpc::kScreenH);
	s.samples.push_back(std::move(x));
}

// The main loop waits for VBlank with SP = 0x6C00 (the stack top); at an idle
// VBlank everything below is dead stack or the frame of an interrupt that came
// at a different instruction of the wait loop.
constexpr uint32_t kStackTop = 0x6C00, kStackSize = 0x400;

bool timing_only(uint32_t a)
{
	if (a >= 0x6E8C && a <= 0x6E91)
		return true;  // DAC sample player: pointer and count advance with timer 2, not with ticks
	if (a >= kStackTop - kStackSize && a < kStackTop)
		return true;  // stack
	if (a == 0x4FED)
		return true;  // "VBlank handler busy": 0xFF only when the previous handler overran into this VBlank
	return false;
}

void usage()
{
	std::fprintf(stderr, "usage: cf2-gamecheck --rom PATH --input SCRIPT [--save PATH] [--game LIST] [--poison]\n"
	                     "                     [--frames N] [--lang ja|en] [--png DIR] [--max-report K] [--layout FILE] [--quiet]\n");
}

} // namespace

int main(int argc, char **argv)
{
	std::string rom_path, input_path, save_path, game = "all", png_dir, layout_path;
	long frames = -1;
	size_t max_report = 6;
	bool poison = false, quiet = false;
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
		else if (a == "--input") input_path = next();
		else if (a == "--save") save_path = next();
		else if (a == "--game") game = next();
		else if (a == "--poison") poison = true;
		else if (a == "--frames") frames = std::atol(next().c_str());
		else if (a == "--png") png_dir = next();
		else if (a == "--layout") layout_path = next();
		else if (a == "--max-report") max_report = size_t(std::atol(next().c_str()));
		else if (a == "--quiet") quiet = true;
		else if (a == "--lang") opt.language = next() == "en" ? 1 : 0;
		else {
			usage();
			return 1;
		}
	}
	if (rom_path.empty() || input_path.empty()) {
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
	if (!script.load(input_path, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	std::vector<std::pair<std::string, uint64_t>> marks;
	{
		std::ifstream in(input_path);
		std::string line;
		while (std::getline(in, line)) {
			if (line.rfind("# ", 0) != 0)
				continue;
			const auto p = line.rfind(": frame ");
			if (p == std::string::npos)
				continue;
			const std::string name = line.substr(2, p - 2);
			const uint64_t fr = std::strtoull(line.c_str() + p + 8, nullptr, 10);
			if (name == "end" && frames < 0)
				frames = long(fr) + 60;
			marks.emplace_back(name, fr);
		}
	}
	if (frames < 0)
		frames = 1200;

	// --layout FILE: B draws with a pack's layout table (layout.h); the game
	// should stay the same while the picture changes where the layout says.
	cf2::game::layout::Table layout_table;
	if (!layout_path.empty()) {
		std::string lerr;
		if (!cf2::game::layout::load_file(layout_path, layout_table, &lerr)) {
			std::fprintf(stderr, "%s\n", lerr.c_str());
			return 1;
		}
		cf2::game::layout::set_active(&layout_table);
	}
	opt.pin_read_pcs = kRandomReads;
	ngpc::Machine ma(opt), mb(opt);
	if (!ma.load_rom(rom, &err) || !mb.load_rom(rom, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	if (!save_path.empty() && (!ma.flash(0).load_dirty(save_path) || !mb.flash(0).load_dirty(save_path))) {
		std::fprintf(stderr, "cannot read save %s\n", save_path.c_str());
		return 1;
	}
	ma.reset();
	mb.reset();
	cf2rt::Runtime ra(cf2_gen_table), rb(cf2_gen_table);
	// (attach() may install CF2_GAME routines; A must run generated code only)
	if (!ra.attach(ma.cpu(), &err) || !ra.set_overrides({}, &err) || !rb.attach(mb.cpu(), &err) ||
	    !cf2rt::use_game_code(rb, game, poison, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}

	Side a{ "A" }, b{ "B" };
	a.m = &ma;
	b.m = &mb;
	std::map<int64_t, uint8_t> tick_pad;  // A's pad at the VBlank that released each tick
	std::map<int64_t, uint64_t> tick_frame_a;
	// The BIOS copies the pad to RAM 0x6F82-0x6F83 at every VBlank, busy ones
	// included, and the next idle tick's sample shows the last copy. So B also
	// gets A's pad at its other VBlanks, matched by (tick counter, n-th VBlank
	// with that counter value); without this a button released during a busy
	// stretch left B's copy one frame behind A's (bot_trade, docs/findings.md
	// 2026-11-23). The game never reads the copy mid-tick, so this only changes
	// the copy, not what the game logic sees.
	std::map<std::pair<int64_t, uint32_t>, uint8_t> vblank_pad;  // (tick, n) -> A's pad
	int64_t a_vb_tick = INT64_MIN, b_vb_tick = INT64_MIN;
	uint32_t a_vb_n = 0, b_vb_n = 0;
	long frame_a = 0;
	ma.on_vblank_start = [&]() {
		const uint8_t pad = script.buttons_at(uint64_t(frame_a));
		const int64_t t = a.clock.update(tick_of(ma));
		a_vb_n = t == a_vb_tick ? a_vb_n + 1 : 0;
		a_vb_tick = t;
		vblank_pad[{ t, a_vb_n }] = pad;
		if (idle(ma)) {
			if (!tick_pad.count(t)) {
				tick_pad[t] = pad;
				tick_frame_a[t] = uint64_t(frame_a);
			}
		}
		sample(a);
	};
	bool pad_missing = false;
	mb.on_vblank_start = [&]() {
		const int64_t t = b.clock.update(tick_of(mb));
		b_vb_n = t == b_vb_tick ? b_vb_n + 1 : 0;
		b_vb_tick = t;
		const bool release = idle(mb) && t != b.last_tick;  // the VBlank that starts B's next tick
		auto it = tick_pad.find(t);
		auto vb = vblank_pad.find({ t, b_vb_n });
		if (!release && vb != vblank_pad.end())
			mb.set_pad(vb->second);
		else if (it != tick_pad.end())
			mb.set_pad(it->second);
		else if (idle(mb))
			pad_missing = true;
		// entries of ticks B has passed are not needed any more
		while (!vblank_pad.empty() && vblank_pad.begin()->first.first + 4 < t)
			vblank_pad.erase(vblank_pad.begin());
		sample(b);
	};

	uint64_t compared = 0, differing = 0, picture_diffs = 0, picture_fails = 0, picture_tearing = 0;
	int picture_dumps = 0;
	int64_t last_picture_diff = -10;
	std::vector<std::string> reports;
	std::map<uint64_t, std::string> mark_at;  // A frame -> mark name
	for (auto &[n, fr] : marks)
		mark_at[fr] = n;
	std::map<int64_t, std::string> mark_ticks;  // A's tick at each mark
	std::vector<std::pair<std::string, int64_t>> mark_list;
	if (!png_dir.empty())
		fs::create_directories(png_dir);
	std::map<int64_t, std::pair<bool, bool>> tick_result;  // for marks: (compared, picture equal)
	auto compare_ready = [&]() {
		while (!a.samples.empty() && !b.samples.empty()) {
			Sample &x = a.samples.front();
			Sample &y = b.samples.front();
			if (x.tick != y.tick) {
				// a tick one side skipped: drop the older one
				if (x.tick < y.tick)
					a.samples.pop_front();
				else
					b.samples.pop_front();
				continue;
			}
			++compared;
			std::vector<std::string> diffs;
			size_t nd = 0;
			for (uint32_t i = 0; i < 0x3000; ++i) {
				const uint32_t addr = 0x4000 + i;
				if (x.ram[i] != y.ram[i] && !timing_only(addr)) {
					if (nd < 16) {
						char buf[80];
						std::snprintf(buf, sizeof(buf), "RAM %04X: A %02X, B %02X", addr, x.ram[i], y.ram[i]);
						diffs.push_back(buf);
					}
					++nd;
				}
			}
			for (uint32_t i = 0; i < 0x4000; ++i) {
				if (x.vram[i] != y.vram[i]) {
					if (nd < 16) {
						char buf[80];
						std::snprintf(buf, sizeof(buf), "K2GE %04X: A %02X, B %02X", 0x8000 + i, x.vram[i], y.vram[i]);
						diffs.push_back(buf);
					}
					++nd;
				}
			}
			const bool pic = x.picture == y.picture;
			if (!pic) {
				++picture_diffs;
				if (!png_dir.empty() && picture_dumps < 12) {
					++picture_dumps;
					const std::string n = "tick" + std::to_string(x.tick);
					ngpc::write_png((fs::path(png_dir) / (n + "_A.png")).string(), x.picture.data(), ngpc::kScreenW, ngpc::kScreenH);
					ngpc::write_png((fs::path(png_dir) / (n + "_B.png")).string(), y.picture.data(), ngpc::kScreenW, ngpc::kScreenH);
				}
				// The picture is drawn line by line while the game writes VRAM, so
				// the same RAM and VRAM can show a different picture for one frame
				// (tearing) when the writes land at another line. Only a picture that
				// differs on two ticks in a row, or with RAM/VRAM differences, counts.
				if (nd > 0 || last_picture_diff + 1 == x.tick) {
					diffs.push_back("picture differs");
					++picture_fails;
				} else {
					++picture_tearing;
				}
				last_picture_diff = x.tick;
			}
			tick_result[x.tick] = { true, pic && diffs.empty() };
			if (!png_dir.empty() && mark_ticks.count(x.tick)) {
				const std::string &n = mark_ticks[x.tick];
				ngpc::write_png((fs::path(png_dir) / (n + "_A.png")).string(), x.picture.data(), ngpc::kScreenW, ngpc::kScreenH);
				ngpc::write_png((fs::path(png_dir) / (n + "_B.png")).string(), y.picture.data(), ngpc::kScreenW, ngpc::kScreenH);
			}
			if (!diffs.empty()) {
				++differing;
				if (reports.size() < max_report) {
					char buf[160];
					std::snprintf(buf, sizeof(buf), "tick %lld (A frame %" PRIu64 " SP %04X PC %06X, B frame %" PRIu64 " SP %04X PC %06X): %zu differences\n",
					              (long long)x.tick, x.frame, unsigned(x.sp), unsigned(x.pc), y.frame, unsigned(y.sp),
					              unsigned(y.pc), nd + (pic ? 0 : 1));
					std::string r = buf;
					for (const std::string &d : diffs)
						r += "    " + d + "\n";
					reports.push_back(r);
				}
			}
			a.samples.pop_front();
			b.samples.pop_front();
		}
	};

	long frame_b = 0;
	const long max_b = frames * 2 + 600;
	for (; frame_a < frames; ++frame_a) {
		ma.set_pad(script.buttons_at(uint64_t(frame_a)));
		ma.run_frame();
		if (mark_at.count(uint64_t(frame_a))) {
			// the next tick A's loop is released for is the one this screen leads to
			const int64_t t = a.clock.update(tick_of(ma)) + (idle(ma) ? 0 : 1);
			mark_ticks[t] = mark_at[uint64_t(frame_a)];
			mark_list.emplace_back(mark_at[uint64_t(frame_a)], t);
		}
		// keep B one tick behind A, so A has always seen the pad B needs
		const int64_t latest = a.last_tick;
		while (frame_b < max_b && b.clock.update(tick_of(mb)) + 1 < latest) {
			mb.run_frame();
			++frame_b;
		}
		compare_ready();
		if (!quiet && (frame_a + 1) % 5000 == 0)
			std::fprintf(stderr, "frame %ld: %" PRIu64 " ticks compared, %" PRIu64 " differ\n", frame_a + 1, compared, differing);
	}
	compare_ready();

	bool flash_same = true;
	for (uint32_t addr = 0x3f8000; addr < 0x400000; ++addr)
		if (ma.peek(addr) != mb.peek(addr))
			flash_same = false;

	std::printf("cf2-gamecheck: %s%s%s, game code: %s%s\n", input_path.c_str(), save_path.empty() ? "" : " with save ",
	            save_path.c_str(), game.c_str(), poison ? " (poisoned)" : "");
	std::printf("A: %ld frames, last tick %lld, %" PRIu64 " busy VBlanks; B: %ld frames, last tick %lld, %" PRIu64 " busy VBlanks\n",
	            frame_a, (long long)a.last_tick, a.busy_vblanks, frame_b, (long long)b.last_tick, b.busy_vblanks);
	if (a.busy_vblanks != b.busy_vblanks)
		for (const Side *sd : { &a, &b }) {
			std::printf("%s busy VBlanks (frame:tick):", sd->name);
			for (const auto &[fr, t] : sd->busy)
				std::printf(" %" PRIu64 ":%lld", fr, (long long)t);
			std::printf("\n");
		}
	std::printf("ticks compared: %" PRIu64 ", differing: %" PRIu64 "; picture differs at %" PRIu64 " (%" PRIu64
	            " single-tick tearing with the same RAM/VRAM, not counted)\n",
	            compared, differing, picture_diffs, picture_tearing);
	std::printf("save flash 0x3F8000-0x3FFFFF: %s\n", flash_same ? "same" : "DIFFERENT");
	if (pad_missing)
		std::printf("warning: B reached an idle tick A never reached; its pad was left as it was\n");
	const cf2rt::Stats &s = rb.stats();
	std::printf("B overrides: %" PRIu64 " calls, %" PRIu64 " states charged\n", s.override_calls, s.override_states);
	for (size_t i = 0; i < rb.overrides().size(); ++i)
		std::printf("  %06X %-28s %10" PRIu64 " calls %12" PRIu64 " states\n", rb.overrides()[i].addr,
		            rb.overrides()[i].name, rb.m_ov_counts[i].first, rb.m_ov_counts[i].second);
	for (const auto &[n, t] : mark_list) {
		auto it = tick_result.find(t);
		std::printf("mark %-24s tick %5lld: %s\n", n.c_str(), (long long)t,
		            it == tick_result.end() ? "not compared" : it->second.second ? "same RAM, VRAM and picture" : "DIFFERENT");
	}
	for (const std::string &r : reports)
		std::printf("%s", r.c_str());
	const bool ok = differing == 0 && flash_same && compared > 0;
	std::printf(ok ? "RESULT: same game\n" : "RESULT: DIFFERENT\n");
	ra.detach();
	rb.detach();
	return ok ? 0 : 3;
}
