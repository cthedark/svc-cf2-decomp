// SPDX-License-Identifier: MIT
// cf2-hires-check: runs an input script on the recompiled game, headless, with the
// hi-res renderer's line record installed (docs/upscale.md).
//
//   cf2-hires-check --rom PATH --input SCRIPT [--save PATH] [--frames N] [--pin]
//                   [--lang FILE.json] [--gfx PACK]... [--hires PACK]...
//                   [--check N|cycle] [--every K] [--stats]
//                   [--time N] [--filter nearest|epx]
//                   [--shots F,...] [--shot-scale N] [--out DIR] [--check-art] [--no-tap]
//                   [--edges] [--no-hires-text]
//
// --check N     every K-th frame (--every, default 1): render at scale N with the
//               nearest filter and no hi-res art, compare with the native frame
//               scaled by N, pixel for pixel. "cycle" uses N = 1 + frame % 8.
// --stats       how often the K2GE state changes between lines (RecordStats).
// --time N      time the hi-res render at scale N (--filter, --hires) per frame.
// --shots F,... at these frames write DIR/f_FFFFFF_native.png, _nearest.png and
//               _epx.png at --shot-scale (default 4), and _hires.png with --hires,
//               hi-res text or --edges: packs, text and the edge pass with the
//               --filter given (epx when none is given).
// --lang FILE   a language file, wired as cf2 does: its strings, override packs,
//               "hires" packs (added to --hires) and, at scale >= 2, the hi-res text
//               layer (its "hires_fonts") as the first art provider of _hires.png and
//               --time (--no-hires-text: off). Checked renders never use it.
// --edges       the cross-layer edge pass (Renderer::set_edges) in _hires and --time.
// --check-art  the checked renders use the --hires packs too (a pack of nearest
//               upscales must still give the native frame exactly).
// --no-tap      run without the line record (no checks, timing or shots): with the
//               final state hash, shows the renderer never changes the game.
// At the end it prints a hash of work RAM, VRAM and the last native frame.
// The save file is read only. Exit status 1 when any checked frame differs.
#include "gfx/override.h"
#include "gfx/pack.h"
#include "hires/art.h"
#include "hires/record.h"
#include "hires/render.h"
#include "hires/text_art.h"
#include "hires/text_layer.h"
#include "hires/text_records.h"
#include "ngpc/image.h"
#include "ngpc/input_script.h"
#include "ngpc/machine.h"
#include "game/l10n.h"
#include "override.h"
#include "rt.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

extern const cf2rt::GenTable cf2_gen_table;

namespace fs = std::filesystem;
using namespace cf2::hires;

namespace {

std::set<long> parse_frames(const char *s)
{
	std::set<long> out;
	std::stringstream ss(s);
	std::string item;
	while (std::getline(ss, item, ','))
		if (!item.empty())
			out.insert(std::atol(item.c_str()));
	return out;
}

bool load_packs(const std::vector<std::string> &paths, cf2::gfx::Pack &out, std::string *err)
{
	for (const std::string &p : paths) {
		cf2::gfx::Pack one;
		if (!one.load(p, err))
			return false;
		out.merge(one);
	}
	return true;
}

const char *kUsage =
	"usage: cf2-hires-check --rom PATH --input SCRIPT [--save PATH] [--frames N] [--pin] [--lang FILE.json]\n"
	"       [--gfx PACK]... [--hires PACK]... [--check N|cycle] [--every K] [--stats] [--time N]\n"
	"       [--filter nearest|epx] [--shots F,...] [--shot-scale N] [--out DIR] [--edges] [--no-hires-text]\n";

} // namespace

int main(int argc, char **argv)
{
	std::string rom_path, input_path, save_path, lang_path, out_dir = "work/hires/shots", check_arg;
	std::vector<std::string> gfx_paths, hires_paths;
	long frames = -1, every = 1;
	int time_n = 0, shot_n = 4;
	bool pin = false, stats = false, check_art = false, no_tap = false, edges = false, hires_text_arg = true;
	bool filter_given = false;
	Filter filter = Filter::Nearest;
	std::set<long> shots;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--rom" && i + 1 < argc) rom_path = argv[++i];
		else if (a == "--input" && i + 1 < argc) input_path = argv[++i];
		else if (a == "--save" && i + 1 < argc) save_path = argv[++i];
		else if (a == "--frames" && i + 1 < argc) frames = std::atol(argv[++i]);
		else if (a == "--lang" && i + 1 < argc) lang_path = argv[++i];
		else if (a == "--gfx" && i + 1 < argc) gfx_paths.push_back(argv[++i]);
		else if (a == "--hires" && i + 1 < argc) hires_paths.push_back(argv[++i]);
		else if (a == "--check" && i + 1 < argc) check_arg = argv[++i];
		else if (a == "--every" && i + 1 < argc) every = std::max(1L, std::atol(argv[++i]));
		else if (a == "--stats") stats = true;
		else if (a == "--time" && i + 1 < argc) time_n = std::clamp(std::atoi(argv[++i]), 1, 8);
		else if (a == "--filter" && i + 1 < argc) {
			if (!parse_filter(argv[++i], &filter)) {
				std::fprintf(stderr, "unknown filter %s (nearest, epx)\n", argv[i]);
				return 1;
			}
			filter_given = true;
		}
		else if (a == "--edges") edges = true;
		else if (a == "--no-hires-text") hires_text_arg = false;
		else if (a == "--shots" && i + 1 < argc) shots = parse_frames(argv[++i]);
		else if (a == "--shot-scale" && i + 1 < argc) shot_n = std::clamp(std::atoi(argv[++i]), 1, 8);
		else if (a == "--out" && i + 1 < argc) out_dir = argv[++i];
		else if (a == "--pin") pin = true;
		else if (a == "--check-art") check_art = true;
		else if (a == "--no-tap") no_tap = true;
		else {
			std::fputs(kUsage, stderr);
			return 1;
		}
	}
	if (rom_path.empty() || input_path.empty()) {
		std::fputs(kUsage, stderr);
		return 1;
	}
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
	if (frames < 0)
		frames = shots.empty() ? 1200 : *shots.rbegin() + 1;

	cf2::gfx::Pack gfx, hires_pack;
	if (!load_packs(gfx_paths, gfx, &err) || !load_packs(hires_paths, hires_pack, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	cf2::game::l10n::Language lang;
	if (!lang_path.empty()) {
		if (!lang.load(lang_path, rom, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
		bool found = false;
		if (!cf2::gfx::load_language_graphics(lang_path, gfx, &found, &err) ||
		    !cf2::gfx::load_language_hires(lang_path, hires_pack, &found, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
	}
	// The hi-res text layer, as cf2 wires it (src/apps/cf2/main.cpp).
	cf2::hires::text::Layer hires_text;
	const bool text_on = hires_text_arg && !lang_path.empty();
	if (text_on) {
		if (!hires_text.load_pack(lang_path, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
		hires_text.set_native(&lang.fonts());
		cf2::hires::text::records().on = true;
	}
	cf2::hires::text::TextArt text_art(hires_text);
	PackArt art;
	if (!hires_pack.items().empty() && !art.load(hires_pack, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}

	ngpc::Options opt;
	if (pin)
		opt.pin_read_pcs = { 0x2006E3, 0x2006E7, 0x200712, 0x200716, 0x20293F, 0x202945 };
	ngpc::Machine m(opt);
	if (!m.load_rom(rom, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	if (!save_path.empty() && !m.flash(0).load_dirty(save_path)) {
		std::fprintf(stderr, "cannot read save %s\n", save_path.c_str());
		return 1;
	}
	m.reset();
	cf2rt::Runtime rt(cf2_gen_table);
	if (!rt.attach(m.cpu(), &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	rt.record_fallback_pcs = false;
	if (!lang_path.empty()) {
		m.flash(1).attach(cf2::game::l10n::chip_image(lang));
		cf2::game::l10n::set_active(&lang);
		if (!cf2rt::use_game_code(rt, "all", false, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
	}
	std::unique_ptr<cf2::gfx::TileOverrides> ovr;
	if (!gfx.items().empty()) {
		ovr = std::make_unique<cf2::gfx::TileOverrides>(gfx);
		ovr->install(m.video());
	}
	FrameRecord rec;
	rec.collect_stats = stats;
	if (!no_tap)
		m.video().line_tap = &rec;

	const int cycle = check_arg == "cycle";
	const int check_n = check_arg.empty() || cycle ? 0 : std::clamp(std::atoi(check_arg.c_str()), 1, 8);
	Renderer checker[9];
	for (int n = 1; n <= 8; ++n) {
		checker[n].set_scale(n);
		if (check_art && !art.empty())
			checker[n].set_art(&art);
	}
	Renderer timed;
	timed.set_scale(time_n ? time_n : 1);
	timed.set_filter(filter);
	timed.set_edges(edges);
	if (!art.empty())
		timed.set_art(&art);
	if (text_on && time_n >= 2)
		timed.add_provider(&text_art);
	std::vector<uint32_t> hi(size_t(1280 * 1216)), ref(hi.size());
	long checked = 0, bad_frames = 0, first_bad = -1;
	uint64_t bad_px = 0, checked_px = 0;
	double time_total = 0, time_max = 0;
	long timed_frames = 0;
	if (!shots.empty())
		fs::create_directories(out_dir);

	for (long fr = 0; fr < frames && !m.shutdown_requested(); ++fr) {
		m.set_pad(script.buttons_at(uint64_t(fr)));
		m.run_frame();
		if (!rec.complete())
			continue;
		if ((check_n || cycle) && fr % every == 0) {
			const int n = cycle ? 1 + int(fr % 8) : check_n;
			const int W = 160 * n;
			checker[n].render(rec, hi.data(), W);
			scale_nearest(m.framebuffer(), n, ref.data(), W);
			const size_t px = size_t(W) * size_t(152 * n);
			uint64_t bad = 0;
			for (size_t i = 0; i < px; ++i)
				bad += hi[i] != ref[i];
			++checked;
			checked_px += px;
			if (bad) {
				if (first_bad < 0)
					first_bad = fr;
				++bad_frames;
				bad_px += bad;
				if (bad_frames <= 5)
					std::printf("check: frame %ld scale %d: %llu pixels differ\n", fr, n, (unsigned long long)bad);
			}
		}
		if (time_n) {
			if (text_on && text_art.trim())
				timed.invalidate();
			const auto t0 = std::chrono::steady_clock::now();
			timed.render(rec, hi.data(), 160 * time_n);
			const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
			time_total += ms;
			time_max = std::max(time_max, ms);
			++timed_frames;
		}
		if (shots.count(fr)) {
			char name[96];
			std::snprintf(name, sizeof name, "f_%06ld_native.png", fr);
			ngpc::write_png((fs::path(out_dir) / name).string(), m.framebuffer(), 160, 152);
			const int W = 160 * shot_n, H = 152 * shot_n;
			for (int k = 0; k < 3; ++k) {
				if (k == 2 && art.empty() && !(text_on && shot_n >= 2) && !edges)
					break;
				Renderer r;
				r.set_scale(shot_n);
				r.set_filter(k == 0 ? Filter::Nearest : k == 1 || !filter_given ? Filter::Epx : filter);
				if (k == 2) {
					if (!art.empty())
						r.set_art(&art);
					if (text_on && shot_n >= 2)
						r.add_provider(&text_art);
					r.set_edges(edges);
				}
				r.render(rec, hi.data(), W);
				std::snprintf(name, sizeof name, "f_%06ld_%s.png", fr, k == 0 ? "nearest" : k == 1 ? "epx" : "hires");
				ngpc::write_png((fs::path(out_dir) / name).string(), hi.data(), W, H);
			}
		}
	}

	std::printf("%s: %ld frames run\n", fs::path(input_path).filename().string().c_str(), frames);
	if (check_n || cycle)
		std::printf("check: %ld frames checked (%s), %llu pixels, %ld frames differ, %llu pixels differ, first %ld\n",
		            checked, cycle ? "scales 1-8 cycling" : ("scale " + std::to_string(check_n)).c_str(),
		            (unsigned long long)checked_px, bad_frames, (unsigned long long)bad_px, first_bad);
	if (time_n && timed_frames)
		std::printf("time: scale %d filter %s%s: %.3f ms/frame mean, %.3f ms max over %ld frames\n", time_n,
		            filter_name(filter), art.empty() ? "" : " + hires pack", time_total / double(timed_frames), time_max,
		            timed_frames);
	{
		uint64_t h = 0xcbf29ce484222325ull;
		auto mix = [&h](const uint8_t *p, size_t n) {
			for (size_t i = 0; i < n; ++i) {
				h ^= p[i];
				h *= 0x100000001b3ull;
			}
		};
		mix(m.ram().data(), m.ram().size());
		mix(m.video().vram.data(), m.video().vram.size());
		mix(reinterpret_cast<const uint8_t *>(m.framebuffer()), 160 * 152 * 4);
		std::printf("state hash: %016llx (work RAM, VRAM, last native frame)\n", (unsigned long long)h);
	}
	if (stats) {
		const RecordStats &s = rec.stats();
		std::printf("stats: %llu frames recorded\n", (unsigned long long)s.frames);
		for (int c = 0; c < RecordStats::kCats; ++c)
			std::printf("stats: %-17s lines %9llu  frames %8llu  units %10llu  first frame %ld line %ld\n",
			            RecordStats::name(c), (unsigned long long)s.lines[c], (unsigned long long)s.frames_with[c],
			            (unsigned long long)s.units[c], s.first_frame[c], s.first_line[c]);
	}
	if (text_on)
		std::printf("hires text: %zu hi-res fonts, %llu runs recorded, %llu text tiles served\n",
		            hires_text.fonts().size(), (unsigned long long)cf2::hires::text::records().runs_recorded(),
		            (unsigned long long)text_art.served());
	m.video().line_tap = nullptr;
	cf2::hires::text::records().on = false;
	if (ovr)
		ovr->uninstall(m.video());
	rt.detach();
	cf2::game::l10n::set_active(nullptr);
	return bad_frames ? 1 : 0;
}
