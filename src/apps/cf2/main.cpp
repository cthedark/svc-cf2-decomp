// SPDX-License-Identifier: MIT
// cf2: Card Fighters 2 running as recompiled code in an SDL3 window.
//
//   cf2 --rom PATH [--save PATH] [--scale N] [--lang ja|CODE|FILE.json] [--bios-lang ja|en]
//       [--interpreter] [--frames N]
//
// The ROM is still needed at run time for data (graphics, text, cards) and must be
// the one the build recompiled. --interpreter runs the CPU interpreter instead.
// --lang: ja (default) = the ROM's text; CODE = lang/CODE.json; or a language file
// (docs/l10n.md). A language turns on the readable game routines it needs.
// --bios-lang sets the BIOS language byte 0x6F87 (CF2 shows Japanese either way).
// --frames N quits after N frames (for scripted smoke tests).
// --gfx PACK loads an asset override pack (docs/text-graphics.md); a language
// file's "graphics" packs are loaded too.
// Hi-res renderer (docs/upscale.md, "Frontend"): --filter nearest|epx and/or
// --hires PACK (a cf2-gfx/2 pack; a language file's "hires" packs, and hi-res art
// in its "graphics" packs, count too) draw the frame at --scale N (1-8) into a
// 160N x 152N texture. Without them the native 160x152 frame is drawn, scaled by
// the window. --perf prints the hi-res render time per frame at exit.
// Hi-res text (docs/upscale.md, "Hi-res text"): with a language and --scale 2 or
// more, pack text is drawn from the language's hi-res fonts (its "hires_fonts",
// by default third_party/cf2hi16); this turns the hi-res renderer on by itself.
// --no-hires-text keeps the native glyphs.
// Keys: arrows = d-pad, Z = A, X = B, Enter = Option, Esc = quit.
#include "game/l10n.h"
#include "gfx/override.h"
#include "hires/art.h"
#include "hires/record.h"
#include "hires/render.h"
#include "hires/text_art.h"
#include "hires/text_layer.h"
#include "hires/text_records.h"
#include "ngpc/machine.h"
#include "override.h"
#include "rt.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

extern const cf2rt::GenTable cf2_gen_table;

int main(int argc, char **argv)
{
	std::string rom_path, save_path, lang_arg = "ja";  // l10n: --lang
	std::vector<std::string> gfx_packs;                 // gfx: --gfx PACK (docs/text-graphics.md)
	std::vector<std::string> hires_packs;               // hires: --hires PACK (docs/upscale.md)
	std::string filter_arg;                             // hires: --filter
	bool perf = false;
	bool hires_text_arg = true;                         // hires text: --no-hires-text
	int scale = 4;
	bool use_interpreter = false;
	long max_frames = -1;
	ngpc::Options opt;
	opt.audio = true;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--rom" && i + 1 < argc) rom_path = argv[++i];
		else if (a == "--save" && i + 1 < argc) save_path = argv[++i];
		else if (a == "--scale" && i + 1 < argc) scale = std::max(1, std::atoi(argv[++i]));
		else if (a == "--lang" && i + 1 < argc) lang_arg = argv[++i];
		else if (a == "--bios-lang" && i + 1 < argc) opt.language = std::string(argv[++i]) == "en" ? 1 : 0;
		else if (a == "--interpreter") use_interpreter = true;
		else if (a == "--frames" && i + 1 < argc) max_frames = std::atol(argv[++i]);
		else if (a == "--gfx" && i + 1 < argc) gfx_packs.push_back(argv[++i]);
		else if (a == "--hires" && i + 1 < argc) hires_packs.push_back(argv[++i]);
		else if (a == "--filter" && i + 1 < argc) filter_arg = argv[++i];
		else if (a == "--perf") perf = true;
		else if (a == "--no-hires-text") hires_text_arg = false;
		else {
			std::fprintf(stderr, "usage: cf2 --rom PATH [--save PATH] [--scale N] [--lang ja|CODE|FILE.json] [--bios-lang ja|en] [--interpreter] [--frames N] [--gfx PACK]... [--hires PACK]... [--filter nearest|epx] [--perf] [--no-hires-text]\n");
			return 1;
		}
	}
	if (rom_path.empty()) {
		std::fprintf(stderr, "usage: cf2 --rom PATH [--save PATH] [--scale N] [--lang ja|CODE|FILE.json] [--bios-lang ja|en] [--interpreter] [--frames N] [--gfx PACK]... [--hires PACK]... [--filter nearest|epx] [--perf] [--no-hires-text]\n");
		return 1;
	}
	cf2::hires::Filter hires_filter = cf2::hires::Filter::Nearest;
	if (!filter_arg.empty() && !cf2::hires::parse_filter(filter_arg, &hires_filter)) {
		std::fprintf(stderr, "--filter: nearest or epx\n");
		return 1;
	}
	if (lang_arg != "ja" && use_interpreter) {
		std::fprintf(stderr, "--lang needs the recompiled game (the readable text code), not --interpreter\n");
		return 1;
	}
	std::ifstream f(rom_path, std::ios::binary);
	if (!f) {
		std::fprintf(stderr, "cannot open %s\n", rom_path.c_str());
		return 1;
	}
	std::vector<uint8_t> rom((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());

	ngpc::Machine m(opt);
	std::string err;
	if (!m.load_rom(rom, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	if (!save_path.empty() && std::filesystem::exists(save_path))
		m.flash(0).load_dirty(save_path);
	m.reset();
	cf2rt::Runtime rt(cf2_gen_table);
	if (!use_interpreter && !rt.attach(m.cpu(), &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	rt.record_fallback_pcs = false;

	// l10n: a language's strings go into an overlay mapped as flash chip 1 at
	// 0x800000, attached after reset so the BIOS still reports one chip.
	cf2::game::l10n::Language lang;
	if (lang_arg != "ja") {
		const std::string path = lang_arg.find(".json") != std::string::npos ? lang_arg : "lang/" + lang_arg + ".json";
		if (!lang.load(path, rom, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
		const auto &r = lang.report();
		std::fprintf(stderr, "cf2: language %s: %d strings translated, %d failed (shown in Japanese)\n",
		             lang.name().c_str(), r.translated, r.failed);
		for (const std::string &msg : r.messages)
			std::fprintf(stderr, "  %s\n", msg.c_str());
		m.flash(1).attach(cf2::game::l10n::chip_image(lang));
		cf2::game::l10n::set_active(&lang);
		if (!cf2rt::use_game_code(rt, "all", false, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
	}

	// gfx: override packs from --gfx and the language file's "graphics" key. They
	// change only what the renderer draws, never the machine's RAM or VRAM.
	cf2::gfx::Pack gfx_pack;
	for (const std::string &p : gfx_packs) {
		cf2::gfx::Pack one;
		if (!one.load(p, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
		gfx_pack.merge(one);
	}
	if (lang_arg != "ja") {
		bool found = false;
		const std::string path = lang_arg.find(".json") != std::string::npos ? lang_arg : "lang/" + lang_arg + ".json";
		if (!cf2::gfx::load_language_graphics(path, gfx_pack, &found, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
	}
	// hires: packs for the hi-res renderer only (--hires, the language's "hires"),
	// plus any hi-res art in the override packs.
	cf2::gfx::Pack hires_pack;
	for (const std::string &p : hires_packs) {
		cf2::gfx::Pack one;
		if (!one.load(p, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
		hires_pack.merge(one);
	}
	if (lang_arg != "ja") {
		bool found = false;
		const std::string path = lang_arg.find(".json") != std::string::npos ? lang_arg : "lang/" + lang_arg + ".json";
		if (!cf2::gfx::load_language_hires(path, hires_pack, &found, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
	}
	hires_pack.merge(gfx_pack);
	cf2::hires::PackArt hires_art;
	if (!hires_art.load(hires_pack, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	// hires text: the language's hi-res fonts as the renderer's first art provider
	cf2::hires::text::Layer hires_text;
	const bool hires_text_on = hires_text_arg && lang_arg != "ja" && scale >= 2;
	if (hires_text_on) {
		const std::string path = lang_arg.find(".json") != std::string::npos ? lang_arg : "lang/" + lang_arg + ".json";
		if (!hires_text.load_pack(path, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
		hires_text.set_native(&lang.fonts());
		cf2::hires::text::records().on = true;
		std::fprintf(stderr, "cf2: hi-res text: %zu hi-res fonts\n", hires_text.fonts().size());
	}
	cf2::hires::text::TextArt hires_text_art(hires_text);
	const bool hires_on = !filter_arg.empty() || !hires_art.empty() || hires_text_on;
	const int hires_n = std::clamp(scale, 1, 8);
	cf2::hires::FrameRecord hires_rec;
	cf2::hires::Renderer hires;
	std::vector<uint32_t> hires_fb;
	if (hires_on) {
		hires.set_scale(hires_n);
		hires.set_filter(hires_filter);
		if (!hires_art.empty())
			hires.set_art(&hires_art);
		if (hires_text_on)
			hires.add_provider(&hires_text_art);
		hires_fb.assign(size_t(hires.width()) * size_t(hires.height()), 0);
		m.video().line_tap = &hires_rec;
		std::fprintf(stderr, "cf2: hi-res renderer: scale %d, filter %s, %zu art tiles\n", hires_n,
		             cf2::hires::filter_name(hires_filter), hires_art.tile_count());
	}
	double hires_ms = 0, hires_max = 0;
	long hires_frames = 0;

	std::unique_ptr<cf2::gfx::TileOverrides> gfx_ovr;
	if (!gfx_pack.items().empty()) {
		gfx_ovr = std::make_unique<cf2::gfx::TileOverrides>(gfx_pack);
		gfx_ovr->install(m.video());
		std::fprintf(stderr, "cf2: override packs: %zu items\n", gfx_pack.items().size());
	}

	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
		std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
		return 1;
	}
	SDL_Window *win = nullptr;
	SDL_Renderer *ren = nullptr;
	const char *title = use_interpreter ? "Card Fighters 2 (interpreter)" : "Card Fighters 2";
	if (!SDL_CreateWindowAndRenderer(title, ngpc::kScreenW * scale, ngpc::kScreenH * scale, SDL_WINDOW_RESIZABLE, &win,
	                                 &ren)) {
		std::fprintf(stderr, "SDL_CreateWindowAndRenderer: %s\n", SDL_GetError());
		return 1;
	}
	const int tex_w = hires_on ? hires.width() : ngpc::kScreenW, tex_h = hires_on ? hires.height() : ngpc::kScreenH;
	SDL_SetRenderLogicalPresentation(ren, tex_w, tex_h, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
	SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, tex_w, tex_h);
	SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);

	SDL_AudioSpec spec{ SDL_AUDIO_S16, 2, opt.audio_rate };
	SDL_AudioStream *audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
	if (audio)
		SDL_ResumeAudioStreamDevice(audio);
	else
		std::fprintf(stderr, "no audio: %s\n", SDL_GetError());

	const uint64_t frame_ns = uint64_t(1e9 * ngpc::kCyclesPerLine * ngpc::kLinesPerFrame / ngpc::kCpuClock);
	uint64_t next = SDL_GetTicksNS();
	bool quit = false;
	long frame_count = 0;
	while (!quit && !m.shutdown_requested() && (max_frames < 0 || frame_count < max_frames)) {
		++frame_count;
		SDL_Event ev;
		while (SDL_PollEvent(&ev)) {
			if (ev.type == SDL_EVENT_QUIT)
				quit = true;
			if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE)
				quit = true;
		}
		const bool *k = SDL_GetKeyboardState(nullptr);
		uint8_t pad = 0;
		if (k[SDL_SCANCODE_UP]) pad |= ngpc::PAD_UP;
		if (k[SDL_SCANCODE_DOWN]) pad |= ngpc::PAD_DOWN;
		if (k[SDL_SCANCODE_LEFT]) pad |= ngpc::PAD_LEFT;
		if (k[SDL_SCANCODE_RIGHT]) pad |= ngpc::PAD_RIGHT;
		if (k[SDL_SCANCODE_Z]) pad |= ngpc::PAD_A;
		if (k[SDL_SCANCODE_X]) pad |= ngpc::PAD_B;
		if (k[SDL_SCANCODE_RETURN]) pad |= ngpc::PAD_OPTION;
		m.set_pad(pad);

		m.run_frame();

		auto &au = m.audio();
		if (audio && !au.empty())
			SDL_PutAudioStreamData(audio, au.data(), int(au.size() * sizeof(int16_t)));
		au.clear();

		if (hires_on && hires_rec.complete()) {
			const auto t0 = std::chrono::steady_clock::now();
			if (hires_text_on && hires_text_art.trim())
				hires.invalidate();
			hires.render(hires_rec, hires_fb.data(), hires.width());
			const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
			hires_ms += ms;
			hires_max = std::max(hires_max, ms);
			++hires_frames;
			SDL_UpdateTexture(tex, nullptr, hires_fb.data(), hires.width() * 4);
		} else if (!hires_on) {
			SDL_UpdateTexture(tex, nullptr, m.framebuffer(), ngpc::kScreenW * 4);
		}
		SDL_RenderClear(ren);
		SDL_RenderTexture(ren, tex, nullptr, nullptr);
		SDL_RenderPresent(ren);

		next += frame_ns;
		const uint64_t now = SDL_GetTicksNS();
		if (next > now)
			SDL_DelayNS(next - now);
		else if (now - next > 100000000ull)
			next = now;
		if (audio) {
			const int max_queued = opt.audio_rate * 4 / 10;
			while (SDL_GetAudioStreamQueued(audio) > max_queued)
				SDL_DelayNS(1000000);
		}
	}

	if (!save_path.empty()) {
		bool dirty = false;
		for (bool d : m.flash(0).dirty_blocks())
			dirty |= d;
		if (dirty)
			m.flash(0).save_dirty(save_path);
	}
	if (!use_interpreter) {
		const cf2rt::Stats &s = rt.stats();
		std::fprintf(stderr, "cf2: %llu instructions native, %llu interpreted\n", (unsigned long long)s.native,
		             (unsigned long long)s.interp);
	}
	if (perf && hires_frames)
		std::fprintf(stderr, "cf2: hi-res render scale %d filter %s: %.3f ms/frame mean, %.3f ms max, %ld frames\n",
		             hires_n, cf2::hires::filter_name(hires_filter), hires_ms / double(hires_frames), hires_max,
		             hires_frames);
	m.video().line_tap = nullptr;
	rt.detach();
	cf2::game::l10n::set_active(nullptr);
	if (gfx_ovr)
		gfx_ovr->uninstall(m.video());
	SDL_DestroyAudioStream(audio);
	SDL_DestroyTexture(tex);
	SDL_DestroyRenderer(ren);
	SDL_DestroyWindow(win);
	SDL_Quit();
	return 0;
}
