// SPDX-License-Identifier: MIT
// cf2-hires-text-shot: runs the recompiled game headless with a language pack
// and writes, for chosen frames, the native frame, the frame scaled by
// nearest-neighbour and the frame with the hi-res text layer, at each scale
// (docs/upscale.md, "Hi-res text"). The frames are composed by the stub
// compositor (src/hires/text_stub.h) until the renderer core exists.
//
//   cf2-hires-text-shot --rom PATH --input SCRIPT --lang FILE.json --out DIR
//                       [--png-at F,F,...] [--scales 2,4] [--frames N] [--save PATH]
//                       [--game LIST] [--pin] [--no-records] [--hash-out FILE] [--runs-log FILE]
//
// Per frame F and scale N: fF_native.png, fF_nearestN.png, fF_hiresN.png. Each
// shot also checks the stub with no text source against nearest-neighbour
// (the exactness rule; it prints the number of differing pixels, must be 0).
// With the renderer core built (CF2_HIRES_CORE) the hi-res frames come from
// cf2::hires::Renderer with the layer as its art provider (text_art.h), and the
// stub's frame is compared with it (differing pixels printed, must be 0);
// --stub writes the stub's frames instead.
// --runs-log writes the per-frame list of draw records: for each frame with
// runs, "FRAME tiles=T+T.. 'TEXT'" per run (UTF-8), to find screens.
// --probe X,Y prints, for each shot, what the two planes show at native pixel
// (X, Y) on the last line: tile, map entry, and the draw record of that tile.
// --hash-out writes one line per frame: an FNV-1a hash of work RAM, VRAM and
// the frame, so a run with draw records can be compared with one without
// (--no-records): they must be identical (records never change the game).
#include "game/l10n.h"
#include "hires/text_layer.h"
#ifdef CF2_HIRES_CORE
#include "hires/record.h"
#include "hires/render.h"
#include "hires/text_art.h"
#endif
#include "hires/text_records.h"
#include "hires/text_stub.h"
#include "ngpc/image.h"
#include "ngpc/input_script.h"
#include "ngpc/machine.h"
#include "override.h"
#include "rt.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <vector>

extern const cf2rt::GenTable cf2_gen_table;
namespace fs = std::filesystem;
namespace ht = cf2::hires::text;

namespace {

uint64_t fnv(uint64_t h, const uint8_t *p, size_t n)
{
	for (size_t i = 0; i < n; ++i) {
		h ^= p[i];
		h *= 0x100000001B3ull;
	}
	return h;
}

std::set<long> numbers(const std::string &s)
{
	std::set<long> out;
	std::stringstream ss(s);
	std::string item;
	while (std::getline(ss, item, ','))
		if (!item.empty())
			out.insert(std::atol(item.c_str()));
	return out;
}

} // namespace

int main(int argc, char **argv)
{
	std::string rom_path, input_path, out_dir, lang_path, save_path, game, hash_out, runs_log;
	long frames = -1;
	std::set<long> at, scales = { 2, 4 };
	int probe_x = -1, probe_y = -1;
	bool pin = false, records = true, use_stub = false;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--rom" && i + 1 < argc) rom_path = argv[++i];
		else if (a == "--input" && i + 1 < argc) input_path = argv[++i];
		else if (a == "--out" && i + 1 < argc) out_dir = argv[++i];
		else if (a == "--lang" && i + 1 < argc) lang_path = argv[++i];
		else if (a == "--save" && i + 1 < argc) save_path = argv[++i];
		else if (a == "--frames" && i + 1 < argc) frames = std::atol(argv[++i]);
		else if (a == "--game" && i + 1 < argc) game = argv[++i];
		else if (a == "--pin") pin = true;
		else if (a == "--no-records") records = false;
		else if (a == "--stub") use_stub = true;
		else if (a == "--probe" && i + 1 < argc) std::sscanf(argv[++i], "%d,%d", &probe_x, &probe_y);
		else if (a == "--hash-out" && i + 1 < argc) hash_out = argv[++i];
		else if (a == "--runs-log" && i + 1 < argc) runs_log = argv[++i];
		else if (a == "--png-at" && i + 1 < argc) at = numbers(argv[++i]);
		else if (a == "--scales" && i + 1 < argc) scales = numbers(argv[++i]);
		else {
			std::fprintf(stderr, "usage: cf2-hires-text-shot --rom PATH --input SCRIPT --lang FILE.json --out DIR "
			                     "[--png-at F,...] [--scales 2,4] [--frames N] [--save PATH] [--game LIST] [--pin] "
			                     "[--no-records] [--hash-out FILE]\n");
			return 1;
		}
	}
	if (rom_path.empty() || input_path.empty() || lang_path.empty() || (out_dir.empty() && !at.empty())) {
		std::fprintf(stderr, "--rom, --input and --lang are required (and --out with --png-at)\n");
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
		frames = at.empty() ? 1200 : *at.rbegin() + 1;

	cf2::game::l10n::Language lang;
	if (!lang.load(lang_path, rom, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	ht::Layer layer;
	layer.set_native(&lang.fonts());
	if (!layer.load_pack(lang_path, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	std::printf("language %s: %d translated; hi-res fonts:", lang.code().c_str(), lang.report().translated);
	for (const ht::HiFont &hf : layer.fonts())
		std::printf(" %s (scale %d, %zu glyphs)", hf.name().c_str(), hf.scale(), hf.size());
	std::printf("%s\n", layer.fonts().empty() ? " none (native glyphs, Scale2x)" : "");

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
	m.flash(1).attach(cf2::game::l10n::chip_image(lang));
	cf2::game::l10n::set_active(&lang);
	if (game.empty())
		game = "all";
	if (!cf2rt::use_game_code(rt, game, false, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	ht::records().clear();
	ht::records().on = records;
	ht::StubRenderer stub;
	m.video().render_hook = &stub;
#ifdef CF2_HIRES_CORE
	cf2::hires::FrameRecord frec;
	m.video().line_tap = &frec;
	ht::TextArt art(layer);
	cf2::hires::Renderer core_plain, core_text;
	core_text.add_provider(&art);
#else
	use_stub = true;
#endif
	if (!out_dir.empty())
		fs::create_directories(out_dir);
	FILE *hash = hash_out.empty() ? nullptr : std::fopen(hash_out.c_str(), "w");
	if (!hash_out.empty() && !hash) {
		std::fprintf(stderr, "cannot write %s\n", hash_out.c_str());
		return 1;
	}
	FILE *rlog = runs_log.empty() ? nullptr : std::fopen(runs_log.c_str(), "w");
	int bad = 0;
	for (long fr = 0; fr < frames && !m.shutdown_requested(); ++fr) {
		m.set_pad(script.buttons_at(uint64_t(fr)));
		stub.capture = at.count(fr) != 0;
		ht::records().start_frame();
		m.run_frame();
		if (rlog)
			for (const auto &r : ht::records().frame_runs()) {
				if (r->tiles.empty())
					continue;
				std::string txt;
				for (const ht::GlyphRec &g : r->glyphs)
					cf2::game::l10n::append_utf8(txt, g.cp);
				std::fprintf(rlog, "%ld tiles=%u+%zu '%s'\n", fr, unsigned(r->tiles[0]), r->tiles.size(), txt.c_str());
			}
		if (hash) {
			uint64_t h = 0xCBF29CE484222325ull;
			h = fnv(h, m.ram().data(), m.ram().size());
			h = fnv(h, m.video().vram.data(), m.video().vram.size());
			h = fnv(h, reinterpret_cast<const uint8_t *>(m.framebuffer()), sizeof(uint32_t) * ngpc::kScreenW * ngpc::kScreenH);
			std::fprintf(hash, "%ld %016llx\n", fr, (unsigned long long)h);
		}
		if (!stub.capture)
			continue;
		if (probe_x >= 0) {
			const auto &v = stub.line_vram(probe_y);
			for (int p = 0; p < 2; ++p) {
				const int sx = v[p ? 0x34 : 0x32], sy = v[p ? 0x35 : 0x33];
				const int px = (probe_x + sx) & 0xFF, py = (probe_y + sy) & 0xFF;
				const int ea = (p ? 0x1800 : 0x1000) + (py >> 3) * 64 + (px >> 3) * 2;
				const uint16_t entry = uint16_t(v[size_t(ea)] | v[size_t(ea + 1)] << 8);
				ht::TileBytes rb{};
				const ht::Run *r = ht::records().last(uint16_t(entry & 0x1FF), &rb);
				const bool same = r && std::equal(rb.begin(), rb.end(), &v[0x2000 + 16 * (entry & 0x1FF)]);
				std::printf("probe frame %ld plane %d (%d,%d): entry %04X tile %u record %s%s\n", fr, p + 1, probe_x, probe_y,
				            entry, unsigned(entry & 0x1FF), r ? "run " : "none", r ? (same ? "bytes same" : "bytes DIFFER") : "");
				if (r && !same) {
					std::printf("   recorded:");
					for (uint8_t b : rb)
						std::printf(" %02X", b);
					std::printf("\n   now:     ");
					for (int k = 0; k < 16; ++k)
						std::printf(" %02X", v[size_t(0x2000 + 16 * (entry & 0x1FF) + k)]);
					std::printf("\n");
				}
			}
		}
		char name[96];
		std::snprintf(name, sizeof name, "f%06ld_native.png", fr);
		ngpc::write_png((fs::path(out_dir) / name).string(), m.framebuffer(), ngpc::kScreenW, ngpc::kScreenH);
		for (long n : scales) {
			const int sn = int(n);
			const std::vector<uint32_t> near = ht::nearest(m.framebuffer(), sn);
			std::vector<uint32_t> plain, hi;
			stub.compose(sn, nullptr, plain);
			long diff = 0;
			for (size_t i = 0; i < near.size(); ++i)
				diff += near[i] != plain[i];
			ht::StubRenderer::Stats st;
			stub.compose(sn, &layer, hi, &st);
#ifdef CF2_HIRES_CORE
			{
				const int w = ngpc::kScreenW * sn, h = ngpc::kScreenH * sn;
				std::vector<uint32_t> cp(size_t(w * h)), ct(size_t(w * h));
				core_plain.set_scale(sn);
				core_text.set_scale(sn);
				if (art.trim())
					core_text.invalidate();
				core_plain.render(frec, cp.data(), w);
				core_text.render(frec, ct.data(), w);
				long dp = 0, dt = 0;
				for (size_t i = 0; i < cp.size(); ++i) {
					dp += cp[i] != near[i];
					dt += ct[i] != hi[i];
				}
				std::printf("frame %ld x%d: core vs nearest %ld differing pixels; core+text vs stub+text %ld\n", fr, sn, dp, dt);
				bad += dp != 0 || dt != 0;
				if (!use_stub)
					hi = ct;
			}
#endif
			std::snprintf(name, sizeof name, "f%06ld_nearest%d.png", fr, sn);
			ngpc::write_png((fs::path(out_dir) / name).string(), near.data(), ngpc::kScreenW * sn, ngpc::kScreenH * sn);
			std::snprintf(name, sizeof name, "f%06ld_hires%d.png", fr, sn);
			ngpc::write_png((fs::path(out_dir) / name).string(), hi.data(), ngpc::kScreenW * sn, ngpc::kScreenH * sn);
			std::printf("frame %ld x%d: stub vs nearest %ld differing pixels; %llu text tiles, %llu other tiles\n", fr, sn,
			            diff, (unsigned long long)st.text_tiles, (unsigned long long)st.other_tiles);
			bad += diff != 0;
		}
	}
	if (hash)
		std::fclose(hash);
	if (rlog)
		std::fclose(rlog);
	std::printf("cf2-hires-text-shot: %ld frames, %llu runs recorded%s\n", frames,
	            (unsigned long long)ht::records().runs_recorded(), bad ? ", STUB EXACTNESS FAILED" : "");
	m.video().render_hook = nullptr;
#ifdef CF2_HIRES_CORE
	m.video().line_tap = nullptr;
#endif
	rt.detach();
	cf2::game::l10n::set_active(nullptr);
	return bad ? 3 : 0;
}
