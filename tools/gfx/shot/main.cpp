// SPDX-License-Identifier: MIT
// cf2-gfx-scan / cf2-gfx-shot: headless runs for the text-graphics inventory and
// for checking override packs (docs/text-graphics.md, docs/notes-gfx.md).
//
//   cf2-gfx-scan --rom PATH --input SCRIPT --out DIR [--save PATH] [--frames N] [--pin]
//                [--png-at F,...] [--png-every N] [--dump-at F,...] [--scan] [--gfx PACK]...
//   cf2-gfx-shot  the same, on the recompiled game, plus [--lang FILE.json] [--game LIST]
//
// cf2-gfx-scan runs the interpreter; cf2-gfx-shot runs the recompiled code (with
// --lang the readable routines, like cf2 --lang).
// --gfx PACK loads an override pack (a directory with pack.json, or the file);
//   a --lang file's "graphics" packs are loaded too.
// --scan writes a sample whenever the screen's graphics change: 20 frames after
//   at least 24 character tiles, 128 plane map entries or 16 sprites differ from
//   the last sample, s_FFFFFF.png and s_FFFFFF.bin (CPU 0x4000-0xBFFF, 32 KiB: work
//   RAM then K2GE registers and VRAM, the layout of ngpc-run --dump-ram).
// --dump-at F,... writes the same .bin at the given frames (d_FFFFFF.bin).
// PNGs: f_FFFFFF.png. Frames are 0-based. At the end it prints, per pack item,
// the first and last frame it was shown and on how many frames.
#include "gfx/override.h"
#include "gfx/pack.h"
#include "ngpc/image.h"
#include "ngpc/input_script.h"
#include "ngpc/machine.h"
#ifdef CF2_GFX_RECOMP
#include "game/l10n.h"
#include "override.h"
#include "rt.h"
extern const cf2rt::GenTable cf2_gen_table;
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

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

void dump(ngpc::Machine &m, const fs::path &path)
{
	std::ofstream f(path, std::ios::binary);
	f.write(reinterpret_cast<const char *>(m.ram().data()), std::streamsize(m.ram().size()));
	f.write(reinterpret_cast<const char *>(m.video().vram.data()), std::streamsize(m.video().vram.size()));
}

// How much the graphics differ between two VRAM images.
struct Diff {
	int chars = 0, map = 0, sprites = 0;
};
Diff diff(const uint8_t *a, const uint8_t *b)
{
	Diff d;
	for (int t = 0; t < 512; ++t)
		d.chars += std::memcmp(a + 0x2000 + 16 * t, b + 0x2000 + 16 * t, 16) != 0;
	for (int e = 0; e < 2048; ++e)
		d.map += std::memcmp(a + 0x1000 + 2 * e, b + 0x1000 + 2 * e, 2) != 0;
	for (int s = 0; s < 64; ++s)
		d.sprites += std::memcmp(a + 0x800 + 4 * s, b + 0x800 + 4 * s, 4) != 0;
	return d;
}

const char *kUsage =
	"usage: cf2-gfx-scan|cf2-gfx-shot --rom PATH --input SCRIPT --out DIR [--save PATH] [--frames N] [--pin]\n"
	"       [--png-at F,...] [--png-every N] [--dump-at F,...] [--scan] [--gfx PACK]...\n"
	"       cf2-gfx-shot only: [--lang FILE.json] [--game LIST]\n";

} // namespace

int main(int argc, char **argv)
{
	std::string rom_path, input_path, out_dir, save_path, lang_path, game;
	std::vector<std::string> packs;
	long frames = -1, every = 0;
	std::set<long> png_at, dump_at;
	bool pin = false, scan = false;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--rom" && i + 1 < argc) rom_path = argv[++i];
		else if (a == "--input" && i + 1 < argc) input_path = argv[++i];
		else if (a == "--out" && i + 1 < argc) out_dir = argv[++i];
		else if (a == "--save" && i + 1 < argc) save_path = argv[++i];
		else if (a == "--frames" && i + 1 < argc) frames = std::atol(argv[++i]);
		else if (a == "--png-every" && i + 1 < argc) every = std::atol(argv[++i]);
		else if (a == "--png-at" && i + 1 < argc) png_at = parse_frames(argv[++i]);
		else if (a == "--dump-at" && i + 1 < argc) dump_at = parse_frames(argv[++i]);
		else if (a == "--gfx" && i + 1 < argc) packs.push_back(argv[++i]);
		else if (a == "--pin") pin = true;
		else if (a == "--scan") scan = true;
#ifdef CF2_GFX_RECOMP
		else if (a == "--lang" && i + 1 < argc) lang_path = argv[++i];
		else if (a == "--game" && i + 1 < argc) game = argv[++i];
#endif
		else {
			std::fputs(kUsage, stderr);
			return 1;
		}
	}
	if (rom_path.empty() || input_path.empty() || out_dir.empty()) {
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
	if (frames < 0) {
		long last = 1200;
		if (!png_at.empty()) last = std::max(last, *png_at.rbegin() + 1);
		if (!dump_at.empty()) last = std::max(last, *dump_at.rbegin() + 1);
		frames = last;
	}

	cf2::gfx::Pack pack;
	for (const std::string &p : packs) {
		cf2::gfx::Pack one;
		if (!one.load(p, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
		pack.merge(one);
	}
#ifdef CF2_GFX_RECOMP
	cf2::game::l10n::Language lang;
	if (!lang_path.empty()) {
		if (!lang.load(lang_path, rom, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
		bool found = false;
		if (!cf2::gfx::load_language_graphics(lang_path, pack, &found, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
		std::printf("language %s: %d strings translated%s\n", lang.code().c_str(), lang.report().translated,
		            found ? ", override packs from \"graphics\"" : "");
	}
#endif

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
#ifdef CF2_GFX_RECOMP
	cf2rt::Runtime rt(cf2_gen_table);
	if (!rt.attach(m.cpu(), &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	rt.record_fallback_pcs = false;
	if (!lang_path.empty()) {
		m.flash(1).attach(cf2::game::l10n::chip_image(lang));  // after reset, as cf2 does
		cf2::game::l10n::set_active(&lang);
		if (game.empty())
			game = "all";
	}
	if (!game.empty() && !cf2rt::use_game_code(rt, game, false, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
#endif
	std::unique_ptr<cf2::gfx::TileOverrides> ovr;
	if (!pack.items().empty()) {
		ovr = std::make_unique<cf2::gfx::TileOverrides>(pack);
		ovr->install(m.video());
		std::printf("override packs: %zu items\n", pack.items().size());
	}
	struct Seen { long first = -1, last = -1, frames = 0; };
	std::vector<Seen> seen(pack.items().size());

	fs::create_directories(out_dir);
	std::vector<uint8_t> last(0x4000, 0);
	long pending = -1, pngs = 0, samples = 0;
	char name[64];
	for (long fr = 0; fr < frames && !m.shutdown_requested(); ++fr) {
		m.set_pad(script.buttons_at(uint64_t(fr)));
		m.run_frame();
		if (ovr) {
			const auto act = ovr->active_items();
			for (size_t i = 0; i < pack.items().size(); ++i)
				for (const std::string &id : act)
					if (id == pack.items()[i].id) {
						if (seen[i].first < 0) seen[i].first = fr;
						seen[i].last = fr;
						++seen[i].frames;
						break;
					}
		}
		if (png_at.count(fr) || (every > 0 && fr % every == 0)) {
			std::snprintf(name, sizeof name, "f_%06ld.png", fr);
			ngpc::write_png((fs::path(out_dir) / name).string(), m.framebuffer(), ngpc::kScreenW, ngpc::kScreenH);
			++pngs;
		}
		if (dump_at.count(fr)) {
			std::snprintf(name, sizeof name, "d_%06ld.bin", fr);
			dump(m, fs::path(out_dir) / name);
		}
		if (scan) {
			const uint8_t *v = m.video().vram.data();
			if (pending < 0 && fr % 5 == 0) {
				const Diff d = diff(v, last.data());
				if (d.chars >= 24 || d.map >= 128 || d.sprites >= 16)
					pending = fr + 20;
			}
			if (fr == pending) {
				std::snprintf(name, sizeof name, "s_%06ld.png", fr);
				ngpc::write_png((fs::path(out_dir) / name).string(), m.framebuffer(), ngpc::kScreenW, ngpc::kScreenH);
				std::snprintf(name, sizeof name, "s_%06ld.bin", fr);
				dump(m, fs::path(out_dir) / name);
				last.assign(v, v + 0x4000);
				pending = -1;
				++samples;
			}
		}
	}
	std::printf("%ld frames, %ld PNGs, %ld samples in %s\n", frames, pngs, samples, out_dir.c_str());
	for (size_t i = 0; i < seen.size(); ++i) {
		if (seen[i].first < 0)
			std::printf("item %s: never shown\n", pack.items()[i].id.c_str());
		else
			std::printf("item %s: shown frames %ld-%ld (%ld frames)\n", pack.items()[i].id.c_str(), seen[i].first,
			            seen[i].last, seen[i].frames);
	}
	if (ovr)
		ovr->uninstall(m.video());
#ifdef CF2_GFX_RECOMP
	rt.detach();
	cf2::game::l10n::set_active(nullptr);
#endif
	return 0;
}
