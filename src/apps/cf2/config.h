// SPDX-License-Identifier: MIT
// cf2 app settings: the settings file (cf2.ini in the per-user folder) and the
// command line, which overrides it for one run. No SDL here (ROM-free tests).
#pragma once

#include <map>
#include <string>
#include <vector>

namespace cf2app {

// A pack listed in the settings; `on` = false keeps it listed but not loaded.
struct PackEntry {
	std::string path;
	bool on = true;
	bool operator==(const PackEntry &) const = default;
};

// Logical buttons a key or gamepad button can be bound to.
enum class Button { Up, Down, Left, Right, A, B, Option, Menu, FastForward, Fullscreen, Count };
const char *button_id(Button b);    // "up", "a", "fast_forward", ...
const char *button_label(Button b);  // "Up", "A", "Fast-forward", ...

struct Config {
	std::string rom;                 // remembered ROM path
	std::string lang = "ja";         // ja | CODE (lang/CODE.json) | FILE.json
	std::vector<PackEntry> gfx;      // --gfx: override packs
	std::vector<PackEntry> hires;    // --hires: hi-res packs
	int scale = 4;                   // 1-8: window size and hi-res render scale
	std::string filter = "none";     // none (native picture) | nearest | epx
	std::string shader = "none";     // none | a shader's name (shaders/NAME.glsl[p]) | a .glsl/.glslp file
	std::map<std::string, float> shader_params;  // "SHADER.PARAM" -> value (shader.h)
	bool fullscreen = false;
	std::string fit = "integer";     // integer | aspect
	bool vsync = true;
	int volume = 100;                // 0-100
	bool readable_code = false;      // run the readable game routines (always on with a language)
	bool hires_text = true;          // draw pack text from hi-res fonts (scale 2+)
	bool edges = false;              // cross-layer edge smoothing (hi-res, not with nearest)
	std::string bios_lang = "ja";    // BIOS language byte (ja | en)
	// Bindings: SDL scancode names for keys, SDL gamepad button names for pads.
	std::map<Button, std::vector<std::string>> keys, pad;

	Config();  // defaults, bindings included
	bool operator==(const Config &) const = default;
};

// Parses the settings file text into `c` (unknown keys and bad values give
// warnings and are skipped). Missing keys keep their current values.
void parse_ini(const std::string &text, Config &c, std::vector<std::string> *warnings);
std::string write_ini(const Config &c);

bool load_config(const std::string &path, Config &c, std::vector<std::string> *warnings);
bool save_config(const std::string &path, const Config &c, std::string *err);

// Command line options that change settings, applied on top of the file's.
// Returns false with *err for an unknown option or a bad value. Options that
// are not settings (run-time switches) are left to the caller: `handled` gets
// false for them so the caller can parse them.
struct ArgResult {
	bool ok = true;
	bool handled = false;
	int consumed = 0;  // arguments used, the option included
	std::string err;
};
struct ArgState {
	bool gfx_given = false, hires_given = false;  // --gfx/--hires replace the file's lists
};
ArgResult apply_arg(Config &c, ArgState &st, int argc, char **argv, int i);

std::string settings_usage();

} // namespace cf2app
