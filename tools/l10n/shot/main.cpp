// SPDX-License-Identifier: MIT
// cf2-l10n-shot: runs the recompiled game headless with a language and writes
// PNG frames, to see translated text on real screens.
//
//   cf2-l10n-shot --rom PATH --input SCRIPT --out DIR [--lang ja|FILE.json] [--save PATH]
//                 [--frames N] [--png-at F,F,...] [--png-every N] [--game LIST] [--pin]
//                 [--audit FILE.json]
//
// --lang FILE loads a language file (docs/l10n.md) the way cf2 --lang does: the
// overlay becomes flash chip 1 at 0x800000 after reset, the readable game
// routines ("all", or --game LIST) are installed, and the language is active.
// --pin pins the six raster/RTC reads that seed the random numbers (as
// cf2-gamecheck does), so two runs deal the same cards.
// --audit writes what the text renderer did (l10n::Audit): tiles written, writes
// outside the caller's area (must be 0), and the sources still drawn with the
// ROM's own glyphs while the language is active (tools/l10n/audit.py names them).
#include "game/l10n.h"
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

int main(int argc, char **argv)
{
	std::string rom_path, input_path, out_dir, lang_path = "ja", save_path, game;
	std::string save_out;  // names worker: --save-out PATH writes the save flash at the end
	long frames = -1, every = 0;
	std::set<long> at;
	bool pin = false;
	std::string audit_path;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--rom" && i + 1 < argc) rom_path = argv[++i];
		else if (a == "--input" && i + 1 < argc) input_path = argv[++i];
		else if (a == "--out" && i + 1 < argc) out_dir = argv[++i];
		else if (a == "--lang" && i + 1 < argc) lang_path = argv[++i];
		else if (a == "--save" && i + 1 < argc) save_path = argv[++i];
		else if (a == "--save-out" && i + 1 < argc) save_out = argv[++i];
		else if (a == "--frames" && i + 1 < argc) frames = std::atol(argv[++i]);
		else if (a == "--png-every" && i + 1 < argc) every = std::atol(argv[++i]);
		else if (a == "--game" && i + 1 < argc) game = argv[++i];
		else if (a == "--pin") pin = true;
		else if (a == "--audit" && i + 1 < argc) audit_path = argv[++i];
		else if (a == "--png-at" && i + 1 < argc) {
			std::stringstream ss(argv[++i]);
			std::string item;
			while (std::getline(ss, item, ','))
				if (!item.empty())
					at.insert(std::atol(item.c_str()));
		} else {
			std::fprintf(stderr, "usage: cf2-l10n-shot --rom PATH --input SCRIPT --out DIR [--lang ja|FILE.json] "
			                     "[--save PATH] [--save-out PATH] [--frames N] [--png-at F,...] [--png-every N] [--game LIST] [--pin] "
			                     "[--audit FILE.json]\n");
			return 1;
		}
	}
	if (rom_path.empty() || input_path.empty() || out_dir.empty()) {
		std::fprintf(stderr, "--rom, --input and --out are required\n");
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
		frames = at.empty() ? 1200 : *at.rbegin() + 1;
	}

	cf2::game::l10n::Language lang;
	const bool use_lang = lang_path != "ja";
	if (use_lang) {
		if (!lang.load(lang_path, rom, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
		const auto &r = lang.report();
		std::printf("language %s (%s): %d translated, %d empty, %d failed, %zu distinct characters, %zu overlay bytes\n",
		            lang.code().c_str(), lang.name().c_str(), r.translated, r.empty, r.failed, lang.char_count(),
		            lang.overlay().size());
		for (const std::string &m : r.messages)
			std::printf("  %s\n", m.c_str());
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
	if (use_lang) {
		m.flash(1).attach(cf2::game::l10n::chip_image(lang));  // after reset: the game still sees one chip
		cf2::game::l10n::set_active(&lang);
		if (game.empty())
			game = "all";
	}
	if (!game.empty() && !cf2rt::use_game_code(rt, game, false, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	fs::create_directories(out_dir);
	cf2::game::l10n::audit() = cf2::game::l10n::Audit();
	cf2::game::l10n::audit().on = !audit_path.empty();
	long written = 0;
	for (long fr = 0; fr < frames && !m.shutdown_requested(); ++fr) {
		m.set_pad(script.buttons_at(uint64_t(fr)));
		m.run_frame();
		if (at.count(fr) || (every > 0 && fr % every == 0)) {
			char name[64];
			std::snprintf(name, sizeof name, "f%06ld.png", fr);
			ngpc::write_png((fs::path(out_dir) / name).string(), m.framebuffer(), ngpc::kScreenW, ngpc::kScreenH);
			++written;
		}
	}
	std::printf("cf2-l10n-shot: %ld frames, %ld PNGs in %s\n", frames, written, out_dir.c_str());
	if (!save_out.empty() && !m.flash(0).save_dirty(save_out)) {
		std::fprintf(stderr, "cannot write save %s\n", save_out.c_str());
		return 1;
	}
	if (!audit_path.empty()) {
		const cf2::game::l10n::Audit &au = cf2::game::l10n::audit();
		FILE *o = std::fopen(audit_path.c_str(), "w");
		if (!o) {
			std::fprintf(stderr, "cannot write %s\n", audit_path.c_str());
			return 1;
		}
		std::fprintf(o, "{\"script\": \"%s\", \"frames\": %ld, \"language\": \"%s\", \"cells\": %llu, \"violations\": %llu,\n \"tiles\": [",
		             input_path.c_str(), frames, use_lang ? lang.code().c_str() : "ja", (unsigned long long)au.cells,
		             (unsigned long long)au.violations);
		bool first = true;
		for (uint16_t t : au.tiles) {
			std::fprintf(o, "%s%u", first ? "" : ", ", t);
			first = false;
		}
		std::fprintf(o, "],\n \"rom_text\": [");
		first = true;
		for (const auto &[src, s] : au.rom_text) {
			std::fprintf(o, "%s\n  {\"src\": \"0x%06X\", \"draws\": %llu, \"bytes\": \"", first ? "" : ",", src,
			             (unsigned long long)s.draws);
			for (uint8_t b : s.bytes)
				std::fprintf(o, "%02X", b);
			std::fprintf(o, "\"}");
			first = false;
		}
		std::fprintf(o, "]}\n");
		std::fclose(o);
		std::printf("audit: %llu cells, %llu outside their area, %zu tiles, %zu sources in the ROM's glyphs -> %s\n",
		            (unsigned long long)au.cells, (unsigned long long)au.violations, au.tiles.size(), au.rom_text.size(),
		            audit_path.c_str());
	}
	rt.detach();
	cf2::game::l10n::set_active(nullptr);
	return 0;
}
