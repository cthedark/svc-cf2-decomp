// SPDX-License-Identifier: MIT
// ngpc-play: minimal SDL3 frontend for the NGPC machine model.
//
//   ngpc-play --rom PATH [--save PATH] [--scale N] [--lang ja|en]
//
// Keys: arrows = d-pad, Z = A, X = B, Enter = Option, Esc = quit.
// A developer frontend for the machine model; players use cf2 (docs/playing.md).
// Frames are paced by the wall clock at 59.95 Hz whatever the display does; audio
// keeps in sync by nudging its playback rate (src/apps/cf2/pacer.h). --save
// files are written crash-safely (temp file + rename, src/apps/cf2/savefile.h).
#include "ngpc/machine.h"
#include "pacer.h"
#include "savefile.h"
#include "fileutil.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

int main(int argc, char **argv)
{
	std::string rom_path, save_path;
	int scale = 4;
	ngpc::Options opt;
	opt.audio = true;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--rom" && i + 1 < argc) rom_path = argv[++i];
		else if (a == "--save" && i + 1 < argc) save_path = argv[++i];
		else if (a == "--scale" && i + 1 < argc) scale = std::max(1, std::atoi(argv[++i]));
		else if (a == "--lang" && i + 1 < argc) opt.language = std::string(argv[++i]) == "en" ? 1 : 0;
		else {
			std::fprintf(stderr, "usage: ngpc-play --rom PATH [--save PATH] [--scale N] [--lang ja|en]\n");
			return 1;
		}
	}
	if (rom_path.empty()) {
		std::fprintf(stderr, "usage: ngpc-play --rom PATH [--save PATH] [--scale N] [--lang ja|en]\n");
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
	if (!save_path.empty()) {
		std::string used;
		if (!cf2app::load_save(save_path, m.flash(0), &used, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
	}
	m.reset();

	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
		std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
		return 1;
	}
	SDL_Window *win = nullptr;
	SDL_Renderer *ren = nullptr;
	if (!SDL_CreateWindowAndRenderer("ngpc-play", ngpc::kScreenW * scale, ngpc::kScreenH * scale, SDL_WINDOW_RESIZABLE,
	                                 &win, &ren)) {
		std::fprintf(stderr, "SDL_CreateWindowAndRenderer: %s\n", SDL_GetError());
		return 1;
	}
	SDL_SetRenderLogicalPresentation(ren, ngpc::kScreenW, ngpc::kScreenH, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
	SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, ngpc::kScreenW,
	                                     ngpc::kScreenH);
	SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);

	SDL_AudioSpec spec{ SDL_AUDIO_S16, 2, opt.audio_rate };
	SDL_AudioStream *audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
	if (audio)
		SDL_ResumeAudioStreamDevice(audio);
	else
		std::fprintf(stderr, "no audio: %s\n", SDL_GetError());

	cf2app::Pacer pacer(uint64_t(1e9 * ngpc::kCyclesPerLine * ngpc::kLinesPerFrame / ngpc::kCpuClock));
	pacer.start(SDL_GetTicksNS());
	const int audio_target = opt.audio_rate * 4 / 20;  // 50 ms of stereo s16
	bool quit = false;
	while (!quit && !m.shutdown_requested()) {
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
		const int due = pacer.due(SDL_GetTicksNS());
		for (int i = 0; i < due; ++i) {
			m.set_pad(pad);
			m.run_frame();
			pacer.done();
			auto &au = m.audio();
			if (audio && !au.empty())
				SDL_PutAudioStreamData(audio, au.data(), int(au.size() * sizeof(int16_t)));
			au.clear();
		}
		if (audio && due) {
			const int queued = SDL_GetAudioStreamQueued(audio);
			if (queued > audio_target * 5)
				SDL_ClearAudioStream(audio);
			else
				SDL_SetAudioStreamFrequencyRatio(audio, cf2app::drc_ratio(queued, audio_target));
		}

		SDL_UpdateTexture(tex, nullptr, m.framebuffer(), ngpc::kScreenW * 4);
		SDL_RenderClear(ren);
		SDL_RenderTexture(ren, tex, nullptr, nullptr);
		SDL_RenderPresent(ren);

		const uint64_t now = SDL_GetTicksNS();
		if (now < pacer.next())
			SDL_DelayNS(pacer.next() - now);
	}

	if (!save_path.empty()) {
		bool dirty = false;
		for (bool d : m.flash(0).dirty_blocks())
			dirty |= d;
		if (dirty && !cf2app::write_save(save_path, cf2app::encode_save(m.flash(0)), &err))
			std::fprintf(stderr, "%s\n", err.c_str());
	}
	SDL_DestroyAudioStream(audio);
	SDL_DestroyTexture(tex);
	SDL_DestroyRenderer(ren);
	SDL_DestroyWindow(win);
	SDL_Quit();
	return 0;
}
