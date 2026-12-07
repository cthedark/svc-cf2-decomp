// SPDX-License-Identifier: MIT
// cf2: Card Fighters 2 running as recompiled code in an SDL3 window, for players.
// Player guide: docs/playing.md.
//
//   cf2 [--rom PATH] [settings options] [--home DIR] [--save PATH | --no-save]
//       [--interpreter] [--frames N] [--perf] [--paths]
//
// Settings live in cf2.ini in the per-user folder (SDL_GetPrefPath, or --home DIR /
// CF2_HOME); command-line options override them for one run, except the ROM, which
// is remembered. The in-game menu (F1 or Esc; Back on a gamepad) changes them and
// writes cf2.ini. Saves: <home>/saves/<ROM CRC-32>.sav, written crash-safely a
// moment after the game saves and on exit (--save PATH uses that file instead).
//
// The ROM is still needed at run time for data (graphics, text, cards) and must be
// the one the build recompiled (a ROM dropped on the window is checked).
// --interpreter runs the CPU interpreter instead (any ROM).
// --lang: ja (default) = the ROM's text; CODE = lang/CODE.json from the data folder;
// or a language file (docs/l10n.md). A language turns on the readable game routines
// it needs. --bios-lang sets the BIOS language byte 0x6F87 (CF2 shows Japanese
// either way). --frames N quits after N frames (for scripted smoke tests).
// --gfx PACK loads an asset override pack (docs/text-graphics.md); a language
// file's "graphics" packs are loaded too.
// Hi-res renderer (docs/upscale.md, "Frontend"): --filter nearest|epx and/or
// --hires PACK (a cf2-gfx/2 pack; a language file's "hires" packs, and hi-res art
// in its "graphics" packs, count too) draw the frame at --scale N (1-8) into a
// 160N x 152N texture. Without them (--filter none) the native 160x152 frame is
// drawn, scaled by the window. --perf prints the hi-res render time per frame at exit.
// Hi-res text (docs/upscale.md, "Hi-res text"): with a language and --scale 2 or
// more, pack text is drawn from the language's hi-res fonts (its "hires_fonts",
// by default third_party/cf2hi16); this turns the hi-res renderer on by itself.
// --no-hires-text keeps the native glyphs.
// Shaders (docs/playing.md, "Shaders"): --shader NAME runs a RetroArch GLSL shader
// (CRT, LCD, scanlines) on the picture as it is scaled to the window; it needs
// SDL's OpenGL renderer, which cf2 switches to when a shader is chosen. Bundled
// shaders are in third_party/shaders/; the player's own go in <home>/shaders/.
//
// Timing: the game runs at the console's 59.95 frames per second by the wall
// clock, whatever the display's refresh rate or VSync; the pad is read once per
// game frame. Audio keeps in sync by nudging its playback rate (at most 0.5%).
//
// Test hooks (headless with SDL_VIDEO_DRIVER=dummy): --ui "N:KEY,..." presses SDL
// key KEY at loop step N (KEY drop=PATH: PATH dropped on the window); --shot N:FILE.png writes the window at loop step N;
// --input SCRIPT plays a recorded input script (tests/inputs) instead of the
// player's input; --turbo runs as fast as fast-forward (no audio).
#include "config.h"
#include "fileutil.h"
#include "input.h"
#include "overlay.h"
#include "pacer.h"
#include "postfx.h"
#include "savefile.h"
#include "shader.h"

#include "game/l10n.h"
#include "gfx/override.h"
#include "hires/art.h"
#include "hires/record.h"
#include "hires/render.h"
#include "hires/text_art.h"
#include "hires/text_layer.h"
#include "hires/text_records.h"
#include "ngpc/image.h"
#include "ngpc/input_script.h"
#include "ngpc/machine.h"
#include "override.h"
#include "rt.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <vector>

extern const cf2rt::GenTable cf2_gen_table;

namespace {

using namespace cf2app;
namespace fs = std::filesystem;

const char *kOrg = "cvs-cf2-decomp", *kApp = "cf2";

std::FILE *g_log = nullptr;  // <home>/cf2.log: this run's messages, for troubleshooting

void log(const std::string &s)
{
	std::fprintf(stderr, "cf2: %s\n", s.c_str());
	if (g_log) {
		std::fprintf(g_log, "%s\n", s.c_str());
		std::fflush(g_log);
	}
}

std::string absolute(const std::string &p)
{
	if (p.empty())
		return p;
	std::error_code ec;
	const fs::path a = fs::absolute(u8path(p), ec);
	return ec ? p : u8string(a.lexically_normal());
}

// ---------------------------------------------------------------------------
// Folders: per-user home (settings, saves) and data folders (lang/, third_party/)

struct Paths {
	std::string home, config, saves;
	std::vector<std::string> data;  // searched in order for lang/ and fonts
};

Paths find_paths(const std::string &home_arg)
{
	Paths p;
	std::string home = home_arg;
	if (home.empty())
		if (const char *e = std::getenv("CF2_HOME"); e && *e)
			home = e;
	if (home.empty()) {
		if (char *pref = SDL_GetPrefPath(kOrg, kApp)) {
			home = pref;
			SDL_free(pref);
		}
	}
	if (home.empty())
		home = ".";
	p.home = u8string(u8path(home));
	p.config = u8string(u8path(p.home) / "cf2.ini");
	p.saves = u8string(u8path(p.home) / "saves");
	if (const char *e = std::getenv("CF2_DATA_DIR"); e && *e)
		p.data.push_back(e);
	if (const char *b = SDL_GetBasePath()) {
		const fs::path base = u8path(b);
		p.data.push_back(u8string(base / ".." / "share" / "cf2"));  // installed: bin/ next to share/cf2/
		p.data.push_back(u8string(base));                          // unpacked next to the program
	}
#ifdef CF2_SOURCE_DIR
	p.data.push_back(CF2_SOURCE_DIR);  // run from a build folder
#endif
	p.data.push_back(".");
	return p;
}

std::string find_data(const Paths &p, const std::string &rel)
{
	std::error_code ec;
	for (const std::string &d : p.data) {
		const fs::path f = u8path(d) / u8path(rel);
		if (fs::exists(f, ec))
			return u8string(f.lexically_normal());
	}
	return "";
}

// "" for ja; err when a language is named but not found
std::string resolve_lang(const Paths &p, const std::string &lang, std::string *err)
{
	if (lang.empty() || lang == "ja")
		return "";
	std::error_code ec;
	if (lang.find(".json") != std::string::npos) {
		if (fs::exists(u8path(lang), ec))
			return lang;
		const std::string f = find_data(p, lang);
		if (f.empty())
			*err = "language file not found: " + lang;
		return f;
	}
	const std::string f = find_data(p, "lang/" + lang + ".json");
	if (f.empty())
		*err = "language '" + lang + "' not found (looked for lang/" + lang + ".json in the data folders)";
	return f;
}

struct LangChoice {
	std::string id, label;
};

std::string json_string_field(const std::string &text, const std::string &key)
{
	const size_t k = text.find("\"" + key + "\"");
	if (k == std::string::npos)
		return "";
	const size_t q = text.find('"', text.find(':', k) + 1);
	if (q == std::string::npos)
		return "";
	const size_t e = text.find('"', q + 1);
	return e == std::string::npos ? "" : text.substr(q + 1, e - q - 1);
}

std::vector<LangChoice> list_languages(const Paths &p, const std::string &current)
{
	std::vector<LangChoice> out = { { "ja", "Japanese (the ROM's text)" } };
	std::error_code ec;
	for (const std::string &d : p.data) {
		const fs::path dir = u8path(d) / "lang";
		if (!fs::is_directory(dir, ec))
			continue;
		std::vector<fs::path> files;
		for (const auto &e : fs::directory_iterator(dir, ec))
			if (e.path().extension() == ".json")
				files.push_back(e.path());
		std::sort(files.begin(), files.end());
		for (const fs::path &f : files) {
			std::vector<uint8_t> bytes;
			if (!read_file(u8string(f), &bytes))
				continue;
			const std::string text(bytes.begin(), bytes.end());
			if (text.find("cf2-l10n/") == std::string::npos)
				continue;  // names-*.json and other non-language files
			const std::string id = u8string(f.stem());
			if (std::any_of(out.begin(), out.end(), [&](const LangChoice &c) { return c.id == id; }))
				continue;
			std::string name = json_string_field(text, "name");
			const bool ascii = std::all_of(name.begin(), name.end(), [](char c) { return c >= 0x20 && c < 0x7f; });
			out.push_back({ id, (ascii && !name.empty() ? name : id) + " (" + id + ")" });
		}
		break;  // the first data folder with lang/ wins
	}
	if (!std::any_of(out.begin(), out.end(), [&](const LangChoice &c) { return c.id == current; }))
		out.push_back({ current, u8string(u8path(current).filename()) });
	return out;
}

// Shader folders: the player's own (<home>/shaders) first, then the bundled ones.
std::vector<std::string> shader_dirs(const Paths &p)
{
	std::vector<std::string> d = { u8string(u8path(p.home) / "shaders") };
	for (const std::string &x : p.data)
		d.push_back(u8string(u8path(x) / "third_party" / "shaders"));
	return d;
}

// The file of a shader setting (a name or a path); "" with *err when not found.
std::string resolve_shader(const Paths &p, const std::string &shader, std::string *err)
{
	std::error_code ec;
	const std::string ext = u8string(u8path(shader).extension());
	if ((ext == ".glsl" || ext == ".glslp") && fs::exists(u8path(shader), ec))
		return shader;
	for (const ShaderChoice &c : list_shaders(shader_dirs(p)))
		if (c.name == shader)
			return c.path;
	*err = "shader '" + shader + "' not found (looked in " + u8string(u8path(p.home) / "shaders") +
	       " and third_party/shaders in the data folders)";
	return "";
}

// The cartridge this build needs, for messages (src/recompiled/README.md).
const char *const kRomNeeded = "SNK vs. Capcom - Card Fighters 2 - Expand Edition (Japan), CRC32 CCBCFDA7";

// Does this ROM hold the code this build was generated from? (as Runtime::attach checks)
bool rom_matches_build(const std::vector<uint8_t> &rom)
{
	const uint32_t lo = cf2_gen_table.code_lo, hi = cf2_gen_table.code_hi;
	if (lo < 0x200000 || hi < lo || hi - 0x200000 > rom.size())
		return false;
	return crc32(rom.data() + (lo - 0x200000), hi - lo) == cf2_gen_table.code_crc32;
}

// ---------------------------------------------------------------------------
// One run of the game: machine, recompiled code, packs, hi-res renderer.

struct RunOpts {
	bool interpreter = false;
	long max_frames = -1;
	bool perf = false;
	std::string save_override;
	bool no_save = false;
	ngpc::InputScript script;  // --input: test runs play a recorded script instead of the player
	bool use_script = false, turbo = false;
};

// The settings a running session was built from: a change needs a restart.
std::string session_key(const Config &c)
{
	std::string k = c.rom + "|" + c.lang + "|" + c.bios_lang + "|" + (c.readable_code ? "r" : "o") + "|" +
	                (c.hires_text && c.lang != "ja" && c.scale >= 2 ? "t" : "-") + "|";
	for (const PackEntry &e : c.gfx)
		k += (e.on ? "g+" : "g-") + e.path + "|";
	for (const PackEntry &e : c.hires)
		k += (e.on ? "h+" : "h-") + e.path + "|";
	return k;
}

struct Session {
	explicit Session(const ngpc::Options &o) : opt(o), m(o), rt(cf2_gen_table) {}
	~Session()
	{
		m.video().line_tap = nullptr;
		if (attached)
			rt.detach();
		if (lang_active)
			cf2::game::l10n::set_active(nullptr);
		if (hires_text_on)
			cf2::hires::text::records().on = false;
		if (gfx_ovr)
			gfx_ovr->uninstall(m.video());
	}

	ngpc::Options opt;
	ngpc::Machine m;
	cf2rt::Runtime rt;
	bool attached = false, lang_active = false;
	std::string key, save_path, lang_path;
	std::vector<uint8_t> last_saved;
	AutoSave autosave;
	cf2::game::l10n::Language lang;
	cf2::gfx::Pack gfx_pack, hires_pack;
	cf2::hires::PackArt hires_art;
	cf2::hires::text::Layer hires_text;
	cf2::hires::text::TextArt hires_text_art{ hires_text };
	bool hires_text_on = false;
	std::unique_ptr<cf2::gfx::TileOverrides> gfx_ovr;
	// hi-res renderer: on with a filter, hi-res art or hi-res text
	bool hires_on = false;
	int hires_n = 1;
	cf2::hires::Filter hires_filter = cf2::hires::Filter::Nearest;
	std::unique_ptr<cf2::hires::FrameRecord> hires_rec;
	cf2::hires::Renderer hires;
	std::vector<uint32_t> hires_fb;
	double hires_ms = 0, hires_max = 0;
	long hires_frames = 0;
	long frames = 0;  // frames run since this session started

	bool start(const Config &c, const std::vector<uint8_t> &rom, const Paths &paths, const RunOpts &ro, std::string *err);
	void set_video(const Config &c);  // scale and filter, live
	bool write_save_now(std::string *err);
	const uint32_t *picture(int *w, int *h) const
	{
		if (hires_on) {
			*w = hires.width();
			*h = hires.height();
			return hires_fb.data();
		}
		*w = ngpc::kScreenW;
		*h = ngpc::kScreenH;
		return m.framebuffer();
	}
	void run_frame(uint8_t pad);
};

bool Session::start(const Config &c, const std::vector<uint8_t> &rom, const Paths &paths, const RunOpts &ro, std::string *err)
{
	key = session_key(c);
	if (!m.load_rom(rom, err))
		return false;
	if (!ro.no_save) {
		save_path = !ro.save_override.empty() ? ro.save_override : [&] {
			char name[32];
			std::snprintf(name, sizeof(name), "%08X.sav", crc32(rom.data(), rom.size()));
			return u8string(u8path(paths.saves) / name);
		}();
		std::string used, e;
		if (!load_save(save_path, m.flash(0), &used, &e)) {
			*err = "cannot load the save: " + e + " (move it away to start a new game)";
			return false;
		}
		if (!e.empty())
			log("warning: " + e + "; loaded " + used + " instead");
		if (!used.empty())
			log("save: " + used);
		else
			log("save: none yet (" + save_path + ")");
		last_saved = encode_save(m.flash(0));
	}
	m.reset();
	autosave.reset(m.flash(0));
	if (!ro.interpreter) {
		if (!rt.attach(m.cpu(), err))
			return false;
		attached = true;
	}
	rt.record_fallback_pcs = false;

	if (c.lang != "ja" && ro.interpreter) {
		*err = "a language needs the recompiled game (the readable text code), not --interpreter";
		return false;
	}
	lang_path = resolve_lang(paths, c.lang, err);
	if (c.lang != "ja" && lang_path.empty())
		return false;

	// l10n: a language's strings go into an overlay mapped as flash chip 1 at
	// 0x800000, attached after reset so the BIOS still reports one chip.
	if (!lang_path.empty()) {
		if (!lang.load(lang_path, rom, err))
			return false;
		log("language file: " + lang_path);
		const auto &r = lang.report();
		log("language " + lang.name() + ": " + std::to_string(r.translated) + " strings translated, " +
		    std::to_string(r.failed) + " failed (shown in Japanese)");
		for (const std::string &msg : r.messages)
			std::fprintf(stderr, "  %s\n", msg.c_str());
		m.flash(1).attach(cf2::game::l10n::chip_image(lang));
		cf2::game::l10n::set_active(&lang);
		lang_active = true;
		if (!cf2rt::use_game_code(rt, "all", false, err))
			return false;
	} else if (c.readable_code && attached) {
		if (!cf2rt::use_game_code(rt, "all", false, err))
			return false;
		log("readable game code: on");
	}

	// gfx: override packs from --gfx and the language file's "graphics" key. They
	// change only what the renderer draws, never the machine's RAM or VRAM.
	for (const PackEntry &p : c.gfx) {
		if (!p.on)
			continue;
		cf2::gfx::Pack one;
		if (!one.load(p.path, err))
			return false;
		gfx_pack.merge(one);
	}
	if (!lang_path.empty()) {
		bool found = false;
		std::vector<std::string> missing;
		if (!cf2::gfx::load_language_graphics(lang_path, gfx_pack, &found, err, &missing))
			return false;
		for (const std::string &m : missing)
			log("picture pack " + m + " not found (build it with tools/gfx/lang/, docs/l10n.md); text only");
	}
	// hires: packs for the hi-res renderer only (--hires, the language's "hires"),
	// plus any hi-res art in the override packs.
	for (const PackEntry &p : c.hires) {
		if (!p.on)
			continue;
		cf2::gfx::Pack one;
		if (!one.load(p.path, err))
			return false;
		hires_pack.merge(one);
	}
	if (!lang_path.empty()) {
		bool found = false;
		std::vector<std::string> missing;
		if (!cf2::gfx::load_language_hires(lang_path, hires_pack, &found, err, &missing))
			return false;
		for (const std::string &m : missing)
			log("hi-res pack " + m + " not found; skipped");
	}
	hires_pack.merge(gfx_pack);
	if (!hires_art.load(hires_pack, err))
		return false;
	// hires text: the language's hi-res fonts as the renderer's first art provider
	hires_text_on = c.hires_text && !lang_path.empty() && c.scale >= 2;
	if (hires_text_on) {
		if (!hires_text.load_pack(lang_path, err))
			return false;
		hires_text.set_native(&lang.fonts());
		cf2::hires::text::records().on = true;
		log("hi-res text: " + std::to_string(hires_text.fonts().size()) + " hi-res fonts");
	}
	if (!hires_art.empty())
		hires.set_art(&hires_art);
	if (hires_text_on)
		hires.add_provider(&hires_text_art);
	set_video(c);

	if (!gfx_pack.items().empty()) {
		gfx_ovr = std::make_unique<cf2::gfx::TileOverrides>(gfx_pack);
		gfx_ovr->install(m.video());
		log("override packs: " + std::to_string(gfx_pack.items().size()) + " items");
	}
	return true;
}

void Session::set_video(const Config &c)
{
	cf2::hires::Filter f = cf2::hires::Filter::Nearest;
	if (c.filter != "none")
		cf2::hires::parse_filter(c.filter, &f);
	const bool on = c.filter != "none" || !hires_art.empty() || hires_text_on;
	const int n = std::clamp(c.scale, 1, 8);
	if (on) {
		if (!hires_on) {
			// a new record: the old one (if any) missed the frames while it was off
			hires_rec = std::make_unique<cf2::hires::FrameRecord>();
			m.video().line_tap = hires_rec.get();
			hires.invalidate();
		}
		hires.set_scale(n);
		hires.set_filter(f);
		hires.set_edges(c.edges);
		hires_fb.assign(size_t(hires.width()) * size_t(hires.height()), 0);
		// until the renderer has a whole frame (the next one), show the native one enlarged
		const uint32_t *src = m.framebuffer();
		for (int y = 0; y < hires.height(); ++y)
			for (int x = 0; x < hires.width(); ++x)
				hires_fb[size_t(y) * size_t(hires.width()) + size_t(x)] = src[(y / n) * ngpc::kScreenW + x / n];
		if (!hires_on || n != hires_n || f != hires_filter)
			log(std::string("hi-res renderer: scale ") + std::to_string(n) + ", filter " + cf2::hires::filter_name(f) +
			    ", " + std::to_string(hires_art.tile_count()) + " art tiles");
	} else {
		m.video().line_tap = nullptr;
	}
	hires_on = on;
	hires_n = n;
	hires_filter = f;
}

void Session::run_frame(uint8_t pad)
{
	m.set_pad(pad);
	m.run_frame();
	++frames;
	if (hires_on && hires_rec && hires_rec->complete()) {
		const auto t0 = std::chrono::steady_clock::now();
		if (hires_text_on && hires_text_art.trim())
			hires.invalidate();
		hires.render(*hires_rec, hires_fb.data(), hires.width());
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
		hires_ms += ms;
		hires_max = std::max(hires_max, ms);
		++hires_frames;
	}
}

bool Session::write_save_now(std::string *err)
{
	if (save_path.empty())
		return true;
	std::vector<uint8_t> bytes = encode_save(m.flash(0));
	autosave.written();
	if (bytes == last_saved)
		return true;
	if (!write_save(save_path, bytes, err))
		return false;
	log("saved " + save_path + " (frame " + std::to_string(frames) + ")");
	last_saved = std::move(bytes);
	return true;
}

// ---------------------------------------------------------------------------
// The program: window, input, menu, pacing, sessions

struct UiEvent {
	long step;
	std::string key;
};

class App {
public:
	Config file_cfg, cfg;  // the settings file; this run's settings (file + command line)
	Paths paths;
	RunOpts ro;
	std::vector<UiEvent> ui_events;
	std::vector<std::pair<long, std::string>> shots;

	int run();

private:
	SDL_Window *win = nullptr;
	SDL_Renderer *ren = nullptr;
	SDL_Texture *tex = nullptr;
	int tex_w = 0, tex_h = 0;
	SDL_AudioStream *audio = nullptr;
	bool vsync_on = false;
	int window_scale = 0;
	Input input;
	Overlay ov;
	enum class Page { Main, Keys, Pad, Shader } page = Page::Main;
	PostFx fx;                 // the picture shader, when one is chosen and works
	std::string fx_loaded;     // the shader file fx holds ("" = none)
	std::string fx_failed;     // the shader setting that failed (not retried until it changes)
	int capture = -1;  // a Button being bound (keys or pad page), -1 = none
	std::unique_ptr<Session> session;
	std::string session_error;
	Pacer pacer{ uint64_t(1e9 * ngpc::kCyclesPerLine * ngpc::kLinesPerFrame / ngpc::kCpuClock) };
	long frame_count = 0, step = 0, ui_pushed = -1;
	bool quit = false, restart_requested = false, ff = false;
	uint64_t drc_updates = 0;
	uint64_t paced_ns = 0, paced_frames = 0;  // measured game speed (not paused, not fast-forward)
	float drc_min = 1, drc_max = 1;

	uint64_t now() const { return SDL_GetTicksNS(); }
	void message(const std::string &s, uint64_t duration_ns = 3000000000ull)
	{
		log(s);
		ov.show_message(s, now(), duration_ns);
	}
	bool start_session();
	void end_session();
	void finish_game_save();
	void apply_window();
	void apply_audio();
	void apply_shader();
	bool make_renderer(bool opengl);
	float shader_value(const ShaderParam &p) const;
	void edit(const std::function<void(Config &)> &f);
	void save_settings();
	bool restart_pending() const { return session && session_key(cfg) != session->key; }
	void build_menu();
	void open_menu(bool open);
	void handle_menu_event(const SDL_Event &ev);
	void handle_drop(const std::string &path);
	// "Choose the ROM": SDL's file dialog. Its callback may run on another thread,
	// so it only stores the path; the main loop takes it (take_chosen_rom).
	std::mutex chosen_mutex;
	std::string chosen_rom;
	bool choosing = false;  // a dialog is open (main thread only)
	void choose_rom();
	void take_chosen_rom();
	void draw();
	void push_ui_events();
};

void App::save_settings()
{
	std::string err;
	if (!save_config(paths.config, file_cfg, &err))
		message("cannot write settings: " + err);
}

void App::edit(const std::function<void(Config &)> &f)
{
	f(cfg);
	f(file_cfg);
	save_settings();
	apply_window();
	apply_audio();
	for (const std::string &w : input.set_bindings(cfg))
		message(w);
	// live: scale/filter (unless the hi-res text needs a restart for it)
	if (session && !restart_pending())
		session->set_video(cfg);
	apply_shader();
	build_menu();
}

void App::apply_window()
{
	SDL_SetWindowFullscreen(win, cfg.fullscreen);
	if (!cfg.fullscreen) {
		const int want_w = ngpc::kScreenW * cfg.scale, want_h = ngpc::kScreenH * cfg.scale;
		if (window_scale != cfg.scale) {
			SDL_SetWindowSize(win, want_w, want_h);
			window_scale = cfg.scale;
		}
	}
	if (vsync_on != cfg.vsync) {
		vsync_on = SDL_SetRenderVSync(ren, cfg.vsync ? 1 : 0) && cfg.vsync;
		if (cfg.vsync && !vsync_on)
			log(std::string("VSync not available: ") + SDL_GetError());
	}
}

// The renderer: SDL's default, or its OpenGL one (for shaders). Textures and the
// shader's GL objects belong to the old renderer and go with it.
bool App::make_renderer(bool opengl)
{
	if (ren) {
		fx.detach();
		fx_loaded.clear();
		if (tex)
			SDL_DestroyTexture(tex);
		tex = nullptr;
		tex_w = tex_h = 0;
		SDL_DestroyRenderer(ren);
		ren = nullptr;
	}
	if (opengl) {
		ren = SDL_CreateRenderer(win, "opengl");
		if (!ren)
			log(std::string("no OpenGL renderer: ") + SDL_GetError());
	}
	if (!ren)
		ren = SDL_CreateRenderer(win, nullptr);
	if (!ren) {
		std::fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError());
		return false;
	}
	log(std::string("renderer: ") + SDL_GetRendererName(ren));
	vsync_on = !cfg.vsync;  // force apply_window to set it
	apply_window();
	return true;
}

float App::shader_value(const ShaderParam &p) const
{
	auto it = cfg.shader_params.find(shader_param_key(fx.shader().name, p.name));
	return it != cfg.shader_params.end() ? std::clamp(it->second, std::min(p.min, p.max), std::max(p.min, p.max))
	                                      : fx.shader().default_value(p);
}

// Loads the chosen shader (switching to the OpenGL renderer for it) and sets
// its parameters. A shader that fails is reported once and the picture is
// drawn without it.
void App::apply_shader()
{
	if (cfg.shader == "none" || cfg.shader.empty()) {
		if (fx.ready())
			log("shader: none");
		fx.unload();
		fx_loaded.clear();
		fx_failed.clear();
		return;
	}
	if (cfg.shader == fx_failed)
		return;
	auto fail = [&](const std::string &e) {
		fx_failed = cfg.shader;
		fx.unload();
		fx_loaded.clear();
		message("shader " + cfg.shader + ": " + e);
	};
	std::string err;
	const std::string path = resolve_shader(paths, cfg.shader, &err);
	if (path.empty())
		return fail(err);
	fx_failed.clear();
	if (path != fx_loaded) {
		Shader s;
		if (!load_shader(path, &s, &err))
			return fail(err);
		if (!fx.attached()) {
			if (std::string(SDL_GetRendererName(ren)) != "opengl" && !make_renderer(true)) {
				quit = true;
				return;
			}
			if (!fx.attach(ren, &err))
				return fail(err);
			log("shaders: " + fx.gl_info());
		}
		if (!fx.load(s, &err)) {
			log(err);
			return fail("does not compile (the log has the details)");
		}
		fx_loaded = path;
		log("shader: " + path + " (" + std::to_string(s.params.size()) + " parameters)");
	}
	for (const ShaderParam &p : fx.shader().params)
		fx.set_param(p.name, shader_value(p));
}

void App::apply_audio()
{
	if (audio)
		SDL_SetAudioStreamGain(audio, float(cfg.volume) / 100.0f);
}

bool App::start_session()
{
	session_error.clear();
	if (cfg.rom.empty()) {
		session_error = "Drop your Card Fighters 2 ROM on this window, or press O to choose it";
		return false;
	}
	std::vector<uint8_t> rom;
	if (!read_file(cfg.rom, &rom)) {
		session_error = "Cannot open the ROM: " + cfg.rom;
		return false;
	}
	if (!ro.interpreter && !rom_matches_build(rom)) {
		session_error = "Not the ROM cf2 needs: " + u8string(u8path(cfg.rom).filename()) + ". It needs " + kRomNeeded +
		                ". Press O to choose another";
		return false;
	}
	ngpc::Options opt;
	opt.audio = true;
	opt.language = cfg.bios_lang == "en" ? 1 : 0;
	auto s = std::make_unique<Session>(opt);
	std::string err;
	if (!s->start(cfg, rom, paths, ro, &err)) {
		session_error = err;
		log(err);
		return false;
	}
	session = std::move(s);
	pacer.start(now());
	if (audio)
		SDL_ClearAudioStream(audio);
	SDL_SetWindowTitle(win, ro.interpreter ? "Card Fighters 2 (interpreter)" : "Card Fighters 2");
	return true;
}

// The game writes a save over several frames (erase, then program). Before the
// session ends, let it finish (no input, up to 5 seconds), then write the file.
void App::finish_game_save()
{
	if (!session)
		return;
	for (int i = 0; i < 300 && session->autosave.busy(); ++i) {
		session->run_frame(0);
		session->autosave.frame(session->m.flash(0));
	}
	std::string err;
	if (!session->write_save_now(&err))  // a no-op when the file already holds this
		message("SAVE FAILED: " + err);
}

void App::end_session()
{
	if (!session)
		return;
	finish_game_save();
	if (!ro.interpreter) {
		const cf2rt::Stats &s = session->rt.stats();
		std::fprintf(stderr, "cf2: %llu instructions native, %llu interpreted\n", (unsigned long long)s.native,
		             (unsigned long long)s.interp);
	}
	if (ro.perf && session->hires_frames)
		std::fprintf(stderr, "cf2: hi-res render scale %d filter %s: %.3f ms/frame mean, %.3f ms max, %ld frames\n",
		             session->hires_n, cf2::hires::filter_name(session->hires_filter),
		             session->hires_ms / double(session->hires_frames), session->hires_max, session->hires_frames);
	session.reset();
}

void App::handle_drop(const std::string &path)
{
	std::vector<uint8_t> bytes;
	if (!read_file(path, &bytes)) {
		message("cannot open " + path);
		return;
	}
	const std::string text(bytes.begin(), bytes.begin() + long(std::min<size_t>(bytes.size(), 4096)));
	if (path.size() > 5 && path.substr(path.size() - 5) == ".json" && text.find("cf2-l10n/") != std::string::npos) {
		const std::string p = absolute(path);
		edit([&](Config &c) { c.lang = p; });
		restart_requested = true;
		message("language file: " + u8string(u8path(path).filename()) + " (restarting)");
		return;
	}
	if (!ro.interpreter && !rom_matches_build(bytes)) {
		message("not the ROM cf2 needs: " + u8string(u8path(path).filename()) + " (it needs " + kRomNeeded + ")",
		        8000000000ull);
		return;
	}
	const std::string p = absolute(path);
	edit([&](Config &c) { c.rom = p; });
	restart_requested = true;
	message("ROM: " + u8string(u8path(path).filename()));
}

void App::choose_rom()
{
	if (choosing)
		return;
	choosing = true;
	static const SDL_DialogFileFilter filters[] = { { "Neo Geo Pocket Color ROM", "ngc;ngp;npc" }, { "All files", "*" } };
	SDL_ShowOpenFileDialog(
	    [](void *ud, const char *const *files, int) {
		    App &app = *static_cast<App *>(ud);
		    std::lock_guard<std::mutex> lock(app.chosen_mutex);
		    // nullptr: the dialog failed; an empty list: cancelled. Either way the
		    // main loop clears `choosing`; "?" marks a failure to report.
		    app.chosen_rom = !files ? "?" : files[0] ? files[0] : "";
		    if (app.chosen_rom.empty())
			    app.chosen_rom = "-";
	    },
	    this, win, filters, 2, nullptr, false);
}

void App::take_chosen_rom()
{
	std::string path;
	{
		std::lock_guard<std::mutex> lock(chosen_mutex);
		path.swap(chosen_rom);
	}
	if (path.empty())
		return;
	choosing = false;
	if (path == "?")
		message(std::string("cannot open a file dialog: ") + SDL_GetError() + " (drop the ROM on the window instead)");
	else if (path != "-")
		handle_drop(path);
}

void App::open_menu(bool open)
{
	ov.open = open;
	page = Page::Main;
	capture = -1;
	ov.prompt.clear();
	if (open) {
		ov.selected = 0;
		build_menu();
		if (audio)
			SDL_PauseAudioStreamDevice(audio);
	} else {
		if (audio) {
			SDL_ClearAudioStream(audio);
			SDL_ResumeAudioStreamDevice(audio);
		}
		pacer.start(now());
	}
}

template <class T> T cycle(const std::vector<T> &v, const T &cur, int d)
{
	auto it = std::find(v.begin(), v.end(), cur);
	const int i = it == v.end() ? 0 : int(it - v.begin());
	return v[size_t((i + d + int(v.size())) % int(v.size()))];
}

std::string join(const std::vector<std::string> &v)
{
	std::string s;
	for (const std::string &x : v)
		s += (s.empty() ? "" : ", ") + x;
	return s.empty() ? "-" : s;
}

void App::build_menu()
{
	ov.items.clear();
	auto onoff = [](bool b) { return std::string(b ? "on" : "off"); };
	if (page == Page::Keys || page == Page::Pad) {
		const bool keys = page == Page::Keys;
		ov.title = keys ? "Keyboard" : "Gamepad (" + input.gamepad_names() + ")";
		for (int i = 0; i < int(Button::Count); ++i) {
			const Button b = Button(i);
			auto &map = keys ? cfg.keys : cfg.pad;
			ov.items.push_back({ button_label(b), join(map[b]), nullptr, [this, i] {
				                    capture = i;
				                    ov.prompt = std::string("Press a ") + (page == Page::Keys ? "key" : "gamepad button") +
				                                " for " + button_label(Button(i)) + "   (Esc: cancel, Delete: none)";
			                    } });
		}
		ov.items.push_back({ "Reset to defaults", "", nullptr, [this, keys] {
			                    edit([&](Config &c) { (keys ? c.keys : c.pad) = keys ? Config().keys : Config().pad; });
		                    } });
		ov.items.push_back({ "Back", "", nullptr, [this] {
			                    page = Page::Main;
			                    ov.selected = 0;
			                    build_menu();
		                    } });
		ov.footer = "Enter: change   Esc/B: back";
		ov.fix_selection();
		return;
	}
	if (page == Page::Shader) {
		ov.title = "Shader: " + fx.shader().name;
		if (!fx.ready())
			ov.items.push_back({ "(no shader is running)", "", nullptr, nullptr, true });
		const std::string sh = fx.shader().name;
		for (const ShaderParam &p : fx.ready() ? fx.shader().params : std::vector<ShaderParam>{}) {
			char buf[32];
			std::snprintf(buf, sizeof buf, "%g", double(shader_value(p)));
			// labels fit before the value column (23 characters): spaces collapsed,
			// "[...]" notes dropped when too long, then cut
			auto squeeze = [](const std::string &in) {
				std::string o;
				for (char c : in)
					if (c != ' ' || (!o.empty() && o.back() != ' '))
						o += c;
				while (!o.empty() && o.back() == ' ')
					o.pop_back();
				return o;
			};
			std::string label = squeeze(p.label);
			if (label.size() > 23) {
				std::string t;
				int depth = 0;
				for (char c : label) {
					depth += c == '[' ? 1 : 0;
					if (depth == 0)
						t += c;
					depth -= c == ']' && depth > 0 ? 1 : 0;
				}
				if (!squeeze(t).empty())
					label = squeeze(t);
			}
			if (label.size() > 23)
				label = label.substr(0, 22) + ".";
			ov.items.push_back({ label, buf, [this, p, sh](int d) {
				                    const float step = p.step > 0 ? p.step : (p.max - p.min) / 20;
				                    float v = shader_value(p) + float(d) * step;
				                    v = std::clamp(v, std::min(p.min, p.max), std::max(p.min, p.max));
				                    if (step > 0)  // keep values on the steps (no 0.30000001)
					                    v = p.min + std::round((v - p.min) / step) * step;
				                    v = float(std::round(double(v) * 1e5) / 1e5);
				                    edit([&](Config &c) { c.shader_params[shader_param_key(sh, p.name)] = v; });
			                    } });
		}
		ov.items.push_back({ "Reset to defaults", "", nullptr, [this, sh] {
			                    edit([&](Config &c) {
				                    for (auto it = c.shader_params.begin(); it != c.shader_params.end();)
					                    it = it->first.rfind(sh + ".", 0) == 0 ? c.shader_params.erase(it) : std::next(it);
			                    });
		                    } });
		ov.items.push_back({ "Back", "", nullptr, [this] {
			                    page = Page::Main;
			                    ov.selected = 0;
			                    build_menu();
		                    } });
		ov.footer = "Left/Right: change   Esc/B: back";
		ov.fix_selection();
		return;
	}
	ov.title = "Card Fighters 2 - menu (game paused)";
	ov.items.push_back({ "Resume", "", nullptr, [this] { open_menu(false); } });
	// always second, so the items below do not move when a change becomes pending
	ov.items.push_back({ restart_pending() ? "Apply changes (restarts the game)" : "Apply changes", restart_pending() ? "" : "nothing to apply",
	                     nullptr, [this] {
		                     if (!restart_pending())
			                     return;
		                     restart_requested = true;
		                     open_menu(false);
	                     } });
	const auto langs = list_languages(paths, cfg.lang);
	std::string lang_label = cfg.lang;
	for (const LangChoice &l : langs)
		if (l.id == cfg.lang)
			lang_label = l.label;
	ov.items.push_back({ "Language *", lang_label, [this, langs](int d) {
		                    std::vector<std::string> ids;
		                    for (const LangChoice &l : langs)
			                    ids.push_back(l.id);
		                    const std::string next = cycle(ids, cfg.lang, d);
		                    edit([&](Config &c) { c.lang = next; });
	                    } });
	ov.items.push_back({ "Scale", std::to_string(cfg.scale) + "x", [this](int d) {
		                    edit([&](Config &c) { c.scale = std::clamp(c.scale + d, 1, 8); });
	                    } });
	ov.items.push_back({ "Filter", cfg.filter, [this](int d) {
		                    const std::string f = cycle<std::string>({ "none", "nearest", "epx" }, cfg.filter, d);
		                    edit([&](Config &c) { c.filter = f; });
	                    } });
	{
		std::vector<std::string> names = { "none" };
		for (const ShaderChoice &c : list_shaders(shader_dirs(paths)))
			names.push_back(c.name);
		if (std::find(names.begin(), names.end(), cfg.shader) == names.end())
			names.push_back(cfg.shader);  // a file given by path
		std::string label = cfg.shader;
		if (label != "none" && cfg.shader == fx_failed)
			label += " (failed)";
		ov.items.push_back({ "Shader", label, [this, names](int d) {
			                    const std::string next = cycle(names, cfg.shader, d);
			                    edit([&](Config &c) { c.shader = next; });
		                    } });
		if (fx.ready() && !fx.shader().params.empty())
			ov.items.push_back({ "Shader settings...", "", nullptr, [this] {
				                    page = Page::Shader;
				                    ov.selected = 0;
				                    build_menu();
			                    } });
	}
	ov.items.push_back({ "Smooth layer edges", onoff(cfg.edges), [this](int) { edit([&](Config &c) { c.edges = !c.edges; }); } });
	ov.items.push_back({ "Fit to window", cfg.fit, [this](int) {
		                    edit([&](Config &c) { c.fit = c.fit == "integer" ? "aspect" : "integer"; });
	                    } });
	ov.items.push_back({ "Fullscreen", onoff(cfg.fullscreen), [this](int) { edit([&](Config &c) { c.fullscreen = !c.fullscreen; }); } });
	ov.items.push_back({ "VSync", onoff(cfg.vsync), [this](int) { edit([&](Config &c) { c.vsync = !c.vsync; }); } });
	ov.items.push_back({ "Volume", std::to_string(cfg.volume) + "%", [this](int d) {
		                    edit([&](Config &c) { c.volume = std::clamp(c.volume + 10 * d, 0, 100); });
	                    } });
	ov.items.push_back({ "Readable game code *", cfg.lang != "ja" ? std::string("on (language)") : onoff(cfg.readable_code),
	                     [this](int) { edit([&](Config &c) { c.readable_code = !c.readable_code; }); } });
	ov.items.push_back({ "Hi-res text *", onoff(cfg.hires_text), [this](int) { edit([&](Config &c) { c.hires_text = !c.hires_text; }); } });
	if (!cfg.gfx.empty() || !cfg.hires.empty()) {
		ov.items.push_back({ "Packs *", "", nullptr, nullptr, true });
		for (int kind = 0; kind < 2; ++kind) {
			const auto &list = kind ? cfg.hires : cfg.gfx;
			for (size_t i = 0; i < list.size(); ++i)
				ov.items.push_back({ std::string(kind ? "hi-res " : "gfx ") + u8string(u8path(list[i].path).filename()),
				                     onoff(list[i].on), [this, kind, i](int) {
					                     // with --gfx/--hires the file's list is not this run's: leave it alone
					                     const bool same = kind ? cfg.hires == file_cfg.hires : cfg.gfx == file_cfg.gfx;
					                     edit([&](Config &c) {
						                     if (&c == &file_cfg && !same)
							                     return;
						                     auto &l = kind ? c.hires : c.gfx;
						                     if (i < l.size())
							                     l[i].on = !l[i].on;
					                     });
				                     } });
		}
	}
	ov.items.push_back({ "Keyboard...", "", nullptr, [this] {
		                    page = Page::Keys;
		                    ov.selected = 0;
		                    build_menu();
	                    } });
	ov.items.push_back({ "Gamepad...", "", nullptr, [this] {
		                    page = Page::Pad;
		                    ov.selected = 0;
		                    build_menu();
	                    } });
	ov.items.push_back({ "Restart the game", "", nullptr, [this] {
		                    restart_requested = true;
		                    open_menu(false);
	                    } });
	ov.items.push_back({ "Open the save folder", "", nullptr, [this] {
		                    std::string url = "file://" + paths.home;
		                    std::replace(url.begin(), url.end(), '\\', '/');
		                    if (!SDL_OpenURL(url.c_str()))
			                    message(paths.home);
	                    } });
	ov.items.push_back({ "Quit", "", nullptr, [this] { quit = true; } });
	ov.footer = restart_pending() ? "* changed: choose Apply to restart the game" : "* = restarts the game   Esc: resume";
	ov.fix_selection();
}

void App::handle_menu_event(const SDL_Event &ev)
{
	if (capture >= 0) {
		const Button b = Button(capture);
		std::vector<std::string> v;
		bool done = false;
		if (page == Page::Keys && ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
			done = true;
			if (ev.key.scancode == SDL_SCANCODE_ESCAPE) {
				capture = -1;
				ov.prompt.clear();
				return;
			}
			if (ev.key.scancode != SDL_SCANCODE_DELETE && ev.key.scancode != SDL_SCANCODE_BACKSPACE)
				v.push_back(Input::key_name(ev.key.scancode));
		} else if (page == Page::Pad && ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
			done = true;
			v.push_back(Input::pad_button_name(SDL_GamepadButton(ev.gbutton.button)));
		} else if (page == Page::Pad && ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
			if (ev.key.scancode == SDL_SCANCODE_ESCAPE) {
				capture = -1;
				ov.prompt.clear();
				return;
			}
			if (ev.key.scancode == SDL_SCANCODE_DELETE || ev.key.scancode == SDL_SCANCODE_BACKSPACE)
				done = true;
		}
		if (done) {
			capture = -1;
			ov.prompt.clear();
			const bool keys = page == Page::Keys;
			edit([&](Config &c) { (keys ? c.keys : c.pad)[b] = v; });
		}
		return;
	}
	// fixed keys always work in the menu, plus the player's bindings
	Overlay::Nav nav;
	bool have = false;
	if (ev.type == SDL_EVENT_KEY_DOWN) {
		have = true;
		switch (ev.key.scancode) {
		case SDL_SCANCODE_UP: nav = Overlay::Nav::Up; break;
		case SDL_SCANCODE_DOWN: nav = Overlay::Nav::Down; break;
		case SDL_SCANCODE_LEFT: nav = Overlay::Nav::Left; break;
		case SDL_SCANCODE_RIGHT: nav = Overlay::Nav::Right; break;
		case SDL_SCANCODE_RETURN:
		case SDL_SCANCODE_KP_ENTER:
		case SDL_SCANCODE_SPACE: nav = Overlay::Nav::Accept; break;
		case SDL_SCANCODE_ESCAPE:
		case SDL_SCANCODE_BACKSPACE: nav = Overlay::Nav::Back; break;
		default: have = false;
		}
	}
	if (!have)
		for (Button b : input.pressed(ev)) {
			have = true;
			if (b == Button::Up) nav = Overlay::Nav::Up;
			else if (b == Button::Down) nav = Overlay::Nav::Down;
			else if (b == Button::Left) nav = Overlay::Nav::Left;
			else if (b == Button::Right) nav = Overlay::Nav::Right;
			else if (b == Button::A || b == Button::Option) nav = Overlay::Nav::Accept;
			else if (b == Button::B || b == Button::Menu) nav = Overlay::Nav::Back;
			else have = false;
			if (have)
				break;
		}
	if (!have)
		return;
	if (nav == Overlay::Nav::Back) {
		if (page != Page::Main) {
			page = Page::Main;
			ov.selected = 0;
			build_menu();
		} else {
			open_menu(false);
		}
		return;
	}
	ov.nav(nav);
}

void App::draw()
{
	SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
	SDL_RenderClear(ren);
	int ow = 0, oh = 0;
	SDL_GetCurrentRenderOutputSize(ren, &ow, &oh);
	if (session) {
		int pw = 0, ph = 0;
		const uint32_t *px = session->picture(&pw, &ph);
		// where the picture goes: whole multiples of the console's 160x152, or the
		// largest 160:152 rectangle
		float dw, dh;
		if (cfg.fit == "integer") {
			const int k = std::max(1, std::min(ow / ngpc::kScreenW, oh / ngpc::kScreenH));
			dw = float(k * ngpc::kScreenW);
			dh = float(k * ngpc::kScreenH);
		} else {
			const float k = std::min(float(ow) / ngpc::kScreenW, float(oh) / ngpc::kScreenH);
			dw = std::floor(k * ngpc::kScreenW);
			dh = std::floor(k * ngpc::kScreenH);
		}
		const SDL_FRect dst{ std::floor((float(ow) - dw) / 2), std::floor((float(oh) - dh) / 2), dw, dh };
		// through the shader, when one runs; else SDL scales the picture
		if (!fx.ready() || !fx.draw(px, pw, ph, int(dst.x), int(dst.y), int(dw), int(dh), oh, uint64_t(frame_count))) {
			if (!tex || pw != tex_w || ph != tex_h) {
				if (tex)
					SDL_DestroyTexture(tex);
				tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, pw, ph);
				tex_w = pw;
				tex_h = ph;
			}
			SDL_UpdateTexture(tex, nullptr, px, pw * 4);
			// nearest when each texture pixel covers whole screen pixels, else linear
			const bool whole = int(dw) % tex_w == 0 && int(dh) % tex_h == 0;
			SDL_SetTextureScaleMode(tex, whole ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
			SDL_RenderTexture(ren, tex, nullptr, &dst);
		}
	} else {
		const float s = std::max(1.0f, std::floor(float(ow) / 360.0f));
		SDL_SetRenderScale(ren, s, s);
		SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
		SDL_RenderDebugText(ren, 8, 8, "Card Fighters 2");
		std::string e = session_error;
		float y = 28;
		while (!e.empty()) {
			const size_t n = std::min<size_t>(e.size(), size_t(std::max(10.0f, float(ow) / s / 8 - 2)));
			SDL_RenderDebugText(ren, 8, y, e.substr(0, n).c_str());
			e = e.substr(n);
			y += 10;
		}
		SDL_SetRenderDrawColor(ren, 160, 160, 160, 255);
		SDL_RenderDebugText(ren, 8, y + 10, "Choose the ROM: O    Settings: F1    Quit: close the window");
		SDL_SetRenderScale(ren, 1, 1);
	}
	ov.draw(ren, now());
}

void App::push_ui_events()
{
	if (step == ui_pushed)
		return;  // a loop pass without a present: same step, already pushed
	ui_pushed = step;
	for (const UiEvent &u : ui_events) {
		if (u.step != step)
			continue;
		if (u.key.rfind("drop=", 0) == 0) {  // a file dropped on the window
			SDL_Event ev{};
			ev.type = SDL_EVENT_DROP_FILE;
			ev.drop.windowID = SDL_GetWindowID(win);
			ev.drop.data = u.key.c_str() + 5;  // lives as long as ui_events
			SDL_PushEvent(&ev);
			continue;
		}
		const SDL_Scancode sc = SDL_GetScancodeFromName(u.key.c_str());
		for (SDL_EventType t : { SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_UP }) {
			SDL_Event ev{};
			ev.type = t;
			ev.key.scancode = sc;
			ev.key.key = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false);
			ev.key.down = t == SDL_EVENT_KEY_DOWN;
			ev.key.windowID = SDL_GetWindowID(win);
			SDL_PushEvent(&ev);
		}
	}
}

int App::run()
{
	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
		std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
		return 1;
	}
	if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD))
		log(std::string("no gamepad support: ") + SDL_GetError());
	// with a shader chosen, an OpenGL window and renderer from the start
	const bool want_gl = !cfg.shader.empty() && cfg.shader != "none";
	win = SDL_CreateWindow("Card Fighters 2", ngpc::kScreenW * cfg.scale, ngpc::kScreenH * cfg.scale,
	                       SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (want_gl ? SDL_WINDOW_OPENGL : 0));
	if (!win) {
		std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
		return 1;
	}
	if (!make_renderer(want_gl))
		return 1;
	for (const std::string &w : input.set_bindings(cfg))
		message(w);
	input.open_present_gamepads();
	SDL_AudioSpec spec{ SDL_AUDIO_S16, 2, 48000 };
	audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
	if (audio)
		SDL_ResumeAudioStreamDevice(audio);
	else
		log(std::string("no audio: ") + SDL_GetError());
	apply_window();
	apply_shader();
	if (const SDL_DisplayMode *dm = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(win)))
		log("display " + std::to_string(dm->w) + "x" + std::to_string(dm->h) + " at " + std::to_string(dm->refresh_rate) +
		    " Hz, VSync " + (vsync_on ? "on" : "off") + ", video driver " + SDL_GetCurrentVideoDriver());
	apply_audio();

	if (!start_session())
		message(session_error);
	const int audio_target = 48000 * 4 / 20;  // 50 ms of stereo s16 in the device queue
	uint64_t last_present = 0;
	while (!quit) {
		push_ui_events();
		SDL_Event ev;
		while (SDL_PollEvent(&ev)) {
			if (ev.type == SDL_EVENT_QUIT) {
				quit = true;
				continue;
			}
			if (ev.type == SDL_EVENT_DROP_FILE && ev.drop.data) {
				handle_drop(ev.drop.data);
				continue;
			}
			// No game running (no ROM yet, or the wrong one): O, Enter or a click
			// opens the file dialog.
			if (!session && !ov.open &&
			    ((ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat && !(ev.key.mod & SDL_KMOD_ALT) &&
			      (ev.key.scancode == SDL_SCANCODE_O || ev.key.scancode == SDL_SCANCODE_RETURN)) ||
			     ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN)) {
				choose_rom();
				continue;
			}
			const std::string hp = input.handle_event(ev);
			if (!hp.empty()) {
				message(hp);
				if (ov.open)
					build_menu();
			}
			if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat && ev.key.scancode == SDL_SCANCODE_RETURN &&
			    (ev.key.mod & SDL_KMOD_ALT)) {
				edit([&](Config &c) { c.fullscreen = !c.fullscreen; });
				continue;
			}
			if (ov.open) {
				handle_menu_event(ev);
				continue;
			}
			bool repeat = ev.type == SDL_EVENT_KEY_DOWN && ev.key.repeat;
			for (Button b : input.pressed(ev)) {
				if (b == Button::Menu && !repeat) {
					open_menu(true);
					break;
				}
				if (b == Button::Fullscreen && !repeat)
					edit([&](Config &c) { c.fullscreen = !c.fullscreen; });
			}
		}
		take_chosen_rom();
		if (restart_requested) {
			restart_requested = false;
			end_session();
			if (!start_session())
				message(session_error);
		}
		if (ro.max_frames >= 0 && !session &&
		    std::none_of(ui_events.begin(), ui_events.end(), [&](const UiEvent &u) { return u.step >= step; }))
			quit = true;  // a scripted run without a game ends here
		if (quit)
			break;

		// run the game frames that are due by the clock (none while the menu is open)
		int ran = 0;
		const bool want_ff = session && !ov.open && (ro.turbo || input.held(Button::FastForward));
		if (want_ff != ff) {
			ff = want_ff;
			if (!ff)
				pacer.start(now());
		}
		if (session && !ov.open) {
			const uint64_t t0 = now();
			const int due = ff ? 1000 : pacer.due(t0);
			for (int i = 0; i < due && (ro.max_frames < 0 || frame_count < ro.max_frames); ++i) {
				session->run_frame(ro.use_script ? ro.script.buttons_at(uint64_t(session->frames)) : input.pad_bits());
				++frame_count;
				++ran;
				if (!ff)
					pacer.done();
				auto &au = session->m.audio();
				if (audio && !ff && !au.empty())
					SDL_PutAudioStreamData(audio, au.data(), int(au.size() * sizeof(int16_t)));
				au.clear();
				if (session->autosave.frame(session->m.flash(0))) {
					std::string err;
					if (!session->write_save_now(&err))
						message("SAVE FAILED: " + err);
				}
				if (session->m.shutdown_requested())
					quit = true;
				if (ff && now() - t0 > 12000000ull)  // fast-forward: as many as fit in ~12 ms
					break;
			}
			if (!ff && ran) {
				static uint64_t last_t = 0;
				if (last_t && t0 - last_t < 100000000ull) {
					paced_ns += t0 - last_t;
					paced_frames += uint64_t(ran);
				}
				last_t = t0;
			}
			if (audio && ran) {
				const int queued = SDL_GetAudioStreamQueued(audio);
				if (queued > audio_target * 5) {
					SDL_ClearAudioStream(audio);  // after a stall: drop the backlog instead of lagging
				} else {
					const float r = drc_ratio(queued, audio_target);
					SDL_SetAudioStreamFrequencyRatio(audio, r);
					++drc_updates;
					drc_min = std::min(drc_min, r);
					drc_max = std::max(drc_max, r);
				}
			}
			if (ro.max_frames >= 0 && frame_count >= ro.max_frames)
				quit = true;
		}

		const uint64_t t = now();
		const bool present = ran > 0 || ov.open || !session || t - last_present > 100000000ull;
		if (present) {
			draw();
			for (const auto &[n, file] : shots)
				if (n == step) {
					if (SDL_Surface *s = SDL_RenderReadPixels(ren, nullptr)) {
						if (SDL_Surface *c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_XRGB8888)) {
							std::vector<uint32_t> px(size_t(c->w) * size_t(c->h));
							for (int y = 0; y < c->h; ++y)
								std::memcpy(&px[size_t(y) * size_t(c->w)], static_cast<uint8_t *>(c->pixels) + y * c->pitch,
								            size_t(c->w) * 4);
							ngpc::write_png(file, px.data(), c->w, c->h);
							log("shot " + file);
							SDL_DestroySurface(c);
						}
						SDL_DestroySurface(s);
					}
				}
			SDL_RenderPresent(ren);
			last_present = t;
			++step;
		}
		// wait for the next game frame (VSync already waited in RenderPresent)
		const uint64_t t2 = now();
		if (ff)
			continue;
		if (!session || ov.open)
			SDL_DelayNS(16000000ull);
		else if (t2 < pacer.next())
			SDL_DelayNS(vsync_on && present ? std::min<uint64_t>(pacer.next() - t2, 1000000ull) : pacer.next() - t2);
	}
	end_session();
	if (paced_ns)
		log("game speed " + std::to_string(double(paced_frames) * 1e9 / double(paced_ns)) + " frames/s over " +
		    std::to_string(double(paced_ns) / 1e9) + " s (the console: 59.95)");
	if (drc_updates)
		log("audio rate control: ratio " + std::to_string(drc_min) + " - " + std::to_string(drc_max) + ", " +
		    std::to_string(pacer.resyncs) + " clock resyncs");
	SDL_DestroyAudioStream(audio);
	fx.detach();
	if (tex)
		SDL_DestroyTexture(tex);
	SDL_DestroyRenderer(ren);
	SDL_DestroyWindow(win);
	SDL_Quit();
	return 0;
}

void usage()
{
	std::fprintf(stderr,
	             "usage: cf2 [--rom PATH] [options]\n%s"
	             "  --home DIR                 settings and saves folder (default: per-user, see --paths)\n"
	             "  --save PATH | --no-save    use this save file / do not load or write saves\n"
	             "  --interpreter              run the CPU interpreter (any ROM; no languages)\n"
	             "  --frames N  --perf  --paths  --help\n"
	             "Keys (default): arrows, Z = A, X = B, Enter = Option, F1/Esc = menu, Tab = fast-forward,\n"
	             "F11 or Alt+Enter = fullscreen. See docs/playing.md.\n",
	             settings_usage().c_str());
}

bool parse_steps(const std::string &s, std::vector<std::pair<long, std::string>> &out)
{
	size_t p = 0;
	while (p < s.size()) {
		size_t e = s.find(',', p);
		if (e == std::string::npos)
			e = s.size();
		const std::string item = s.substr(p, e - p);
		const size_t c = item.find(':');
		if (c == std::string::npos)
			return false;
		out.emplace_back(std::atol(item.substr(0, c).c_str()), item.substr(c + 1));
		p = e + 1;
	}
	return true;
}

} // namespace

int main(int argc, char **argv)
{
	attach_parent_console();
	App app;
	std::string home_arg;
	for (int i = 1; i + 1 < argc; ++i)
		if (std::string(argv[i]) == "--home")
			home_arg = argv[i + 1];
	app.paths = find_paths(home_arg);
	std::vector<std::string> warnings;
	if (load_config(app.paths.config, app.file_cfg, &warnings))
		for (const std::string &w : warnings)
			log(app.paths.config + ": " + w);
	app.cfg = app.file_cfg;
	ArgState st;
	bool rom_given = false, print_paths = false;
	for (int i = 1; i < argc;) {
		const std::string a = argv[i];
		const ArgResult r = apply_arg(app.cfg, st, argc, argv, i);
		if (r.handled) {
			if (!r.ok) {
				std::fprintf(stderr, "cf2: %s\n", r.err.c_str());
				return 1;
			}
			rom_given |= a == "--rom";
			i += r.consumed;
			continue;
		}
		auto value = [&]() -> std::string {
			if (i + 1 >= argc) {
				std::fprintf(stderr, "cf2: %s: missing value\n", a.c_str());
				std::exit(1);
			}
			i += 2;
			return argv[i - 1];
		};
		if (a == "--home") value();
		else if (a == "--save") app.ro.save_override = absolute(value());
		else if (a == "--no-save") { app.ro.no_save = true; ++i; }
		else if (a == "--interpreter") { app.ro.interpreter = true; ++i; }
		else if (a == "--frames") app.ro.max_frames = std::atol(value().c_str());
		else if (a == "--perf") { app.ro.perf = true; ++i; }
		else if (a == "--turbo") { app.ro.turbo = true; ++i; }
		else if (a == "--input") {
			std::string err;
			if (!app.ro.script.load(value(), &err)) {
				std::fprintf(stderr, "cf2: %s\n", err.c_str());
				return 1;
			}
			app.ro.use_script = true;
		}
		else if (a == "--paths") { print_paths = true; ++i; }
		else if (a == "--ui") {
			std::vector<std::pair<long, std::string>> v;
			if (!parse_steps(value(), v)) {
				std::fprintf(stderr, "cf2: --ui N:KEY,...\n");
				return 1;
			}
			for (auto &[n, k] : v)
				app.ui_events.push_back({ n, k });
		} else if (a == "--shot") {
			if (!parse_steps(value(), app.shots)) {
				std::fprintf(stderr, "cf2: --shot N:FILE.png\n");
				return 1;
			}
		} else {
			usage();
			return a == "--help" || a == "-h" ? 0 : 1;
		}
	}
	if (print_paths) {
		std::printf("settings: %s\nsaves:    %s\n", app.paths.config.c_str(), app.paths.saves.c_str());
		for (const std::string &d : app.paths.data)
			std::printf("data:     %s\n", d.c_str());
		return 0;
	}
	// the ROM is remembered: a --rom (absolute) goes into the settings file
	if (rom_given) {
		app.cfg.rom = absolute(app.cfg.rom);
		if (app.file_cfg.rom != app.cfg.rom) {
			app.file_cfg.rom = app.cfg.rom;
			std::string err;
			if (!save_config(app.paths.config, app.file_cfg, &err))
				log("cannot write settings: " + err);
		}
	}
	for (PackEntry &p : app.cfg.gfx)
		p.path = absolute(p.path);
	for (PackEntry &p : app.cfg.hires)
		p.path = absolute(p.path);
	std::error_code ec;
	fs::create_directories(u8path(app.paths.home), ec);
	g_log = open_file(u8string(u8path(app.paths.home) / "cf2.log"), "w");
	const int rc = app.run();
	if (g_log)
		std::fclose(g_log);
	return rc;
}
