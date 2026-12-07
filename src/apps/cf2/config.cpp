// SPDX-License-Identifier: MIT
#include "config.h"

#include "fileutil.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace cf2app {

namespace {

struct ButtonInfo {
	const char *id, *label;
};
constexpr ButtonInfo kButtons[] = {
	{ "up", "Up" },         { "down", "Down" },   { "left", "Left" },     { "right", "Right" },
	{ "a", "A" },           { "b", "B" },         { "option", "Option" }, { "menu", "Menu" },
	{ "fast_forward", "Fast-forward (hold)" },    { "fullscreen", "Fullscreen" },
};
static_assert(sizeof(kButtons) / sizeof(kButtons[0]) == size_t(Button::Count));

std::string trim(const std::string &s)
{
	size_t a = 0, b = s.size();
	while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r'))
		++a;
	while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r'))
		--b;
	return s.substr(a, b - a);
}

std::vector<std::string> split_list(const std::string &s)
{
	std::vector<std::string> out;
	std::stringstream ss(s);
	std::string item;
	while (std::getline(ss, item, ','))
		if (!trim(item).empty())
			out.push_back(trim(item));
	return out;
}

std::string join_list(const std::vector<std::string> &v)
{
	std::string s;
	for (const std::string &x : v)
		s += (s.empty() ? "" : ", ") + x;
	return s;
}

bool parse_bool(const std::string &v, bool *out)
{
	if (v == "1" || v == "on" || v == "true" || v == "yes") {
		*out = true;
		return true;
	}
	if (v == "0" || v == "off" || v == "false" || v == "no") {
		*out = false;
		return true;
	}
	return false;
}

bool parse_int(const std::string &v, int lo, int hi, int *out)
{
	char *end = nullptr;
	const long n = std::strtol(v.c_str(), &end, 10);
	if (v.empty() || *end || n < lo || n > hi)
		return false;
	*out = int(n);
	return true;
}

bool find_button(const std::string &id, Button *b)
{
	for (int i = 0; i < int(Button::Count); ++i)
		if (id == kButtons[i].id) {
			*b = Button(i);
			return true;
		}
	return false;
}

// One setting; returns an error message or "".
std::string set_value(Config &c, const std::string &key, const std::string &v)
{
	bool b = false;
	if (key == "rom") c.rom = v;
	else if (key == "lang") c.lang = v.empty() ? "ja" : v;
	else if (key == "gfx") c.gfx.push_back({ v, true });
	else if (key == "gfx_off") c.gfx.push_back({ v, false });
	else if (key == "hires") c.hires.push_back({ v, true });
	else if (key == "hires_off") c.hires.push_back({ v, false });
	else if (key == "scale") {
		if (!parse_int(v, 1, 8, &c.scale))
			return "scale: 1-8";
	} else if (key == "filter") {
		if (v != "none" && v != "nearest" && v != "epx")
			return "filter: none, nearest or epx";
		c.filter = v;
	} else if (key == "shader") {
		c.shader = v.empty() ? "none" : v;
	} else if (key.rfind("shader_param.", 0) == 0) {
		const std::string k = key.substr(13);
		char *end = nullptr;
		const float f = std::strtof(v.c_str(), &end);
		if (k.find('.') == std::string::npos || k.front() == '.' || k.back() == '.')
			return "shader_param.SHADER.PARAMETER = number";
		if (v.empty() || *end || !std::isfinite(f))
			return "shader_param: a number";
		c.shader_params[k] = f;
	} else if (key == "fit") {
		if (v != "integer" && v != "aspect")
			return "fit: integer or aspect";
		c.fit = v;
	} else if (key == "volume") {
		if (!parse_int(v, 0, 100, &c.volume))
			return "volume: 0-100";
	} else if (key == "bios_lang") {
		if (v != "ja" && v != "en")
			return "bios_lang: ja or en";
		c.bios_lang = v;
	} else if (key == "edges") {
		if (!parse_bool(v, &b))
			return "edges: on or off";
		c.edges = b;
	} else if (key == "fullscreen" || key == "vsync" || key == "readable_code" || key == "hires_text") {
		if (!parse_bool(v, &b))
			return key + ": on or off";
		(key == "fullscreen" ? c.fullscreen : key == "vsync" ? c.vsync : key == "readable_code" ? c.readable_code : c.hires_text) = b;
	} else if (key.rfind("key.", 0) == 0 || key.rfind("pad.", 0) == 0) {
		Button btn;
		if (!find_button(key.substr(4), &btn))
			return "unknown button " + key.substr(4);
		(key[0] == 'k' ? c.keys : c.pad)[btn] = split_list(v);
	} else {
		return "unknown setting";
	}
	return "";
}

} // namespace

const char *button_id(Button b) { return kButtons[int(b)].id; }
const char *button_label(Button b) { return kButtons[int(b)].label; }

Config::Config()
{
	keys[Button::Up] = { "Up" };
	keys[Button::Down] = { "Down" };
	keys[Button::Left] = { "Left" };
	keys[Button::Right] = { "Right" };
	keys[Button::A] = { "Z" };
	keys[Button::B] = { "X" };
	keys[Button::Option] = { "Return" };
	keys[Button::Menu] = { "F1", "Escape" };
	keys[Button::FastForward] = { "Tab" };
	keys[Button::Fullscreen] = { "F11" };
	// SDL gamepad names: a/b = the bottom/right face buttons on every layout
	pad[Button::Up] = { "dpup" };
	pad[Button::Down] = { "dpdown" };
	pad[Button::Left] = { "dpleft" };
	pad[Button::Right] = { "dpright" };
	pad[Button::A] = { "a" };
	pad[Button::B] = { "b" };
	pad[Button::Option] = { "start" };
	pad[Button::Menu] = { "back", "guide" };
	pad[Button::FastForward] = { "rightshoulder" };
	pad[Button::Fullscreen] = {};
}

void parse_ini(const std::string &text, Config &c, std::vector<std::string> *warnings)
{
	std::stringstream ss(text);
	std::string line;
	int n = 0;
	bool gfx_seen = false, hires_seen = false;
	while (std::getline(ss, line)) {
		++n;
		line = trim(line);
		if (line.empty() || line[0] == '#' || line[0] == ';')
			continue;
		const size_t eq = line.find('=');
		if (eq == std::string::npos) {
			if (warnings)
				warnings->push_back("line " + std::to_string(n) + ": no '='");
			continue;
		}
		const std::string key = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
		// pack lists in the file replace the defaults (none) as a whole
		if ((key == "gfx" || key == "gfx_off") && !gfx_seen) {
			c.gfx.clear();
			gfx_seen = true;
		}
		if ((key == "hires" || key == "hires_off") && !hires_seen) {
			c.hires.clear();
			hires_seen = true;
		}
		const std::string e = set_value(c, key, v);
		if (!e.empty() && warnings)
			warnings->push_back("line " + std::to_string(n) + " (" + key + "): " + e);
	}
}

std::string write_ini(const Config &c)
{
	std::string s = "# cf2 settings. Written by cf2 when settings change in its menu (F1);\n"
	                "# edit while cf2 is not running. Command-line options override them for one run.\n"
	                "# See docs/playing.md.\n";
	auto put = [&](const std::string &k, const std::string &v) { s += k + " = " + v + "\n"; };
	put("rom", c.rom);
	put("lang", c.lang);
	for (const PackEntry &p : c.gfx)
		put(p.on ? "gfx" : "gfx_off", p.path);
	for (const PackEntry &p : c.hires)
		put(p.on ? "hires" : "hires_off", p.path);
	put("scale", std::to_string(c.scale));
	put("filter", c.filter);
	put("shader", c.shader);
	for (const auto &[k, v] : c.shader_params) {
		char buf[32];
		std::snprintf(buf, sizeof buf, "%g", double(v));
		put("shader_param." + k, buf);
	}
	put("fullscreen", c.fullscreen ? "on" : "off");
	put("fit", c.fit);
	put("vsync", c.vsync ? "on" : "off");
	put("volume", std::to_string(c.volume));
	put("readable_code", c.readable_code ? "on" : "off");
	put("hires_text", c.hires_text ? "on" : "off");
	put("edges", c.edges ? "on" : "off");
	put("bios_lang", c.bios_lang);
	s += "# Keys: SDL key names (comma-separated for more than one). Gamepad: SDL button names\n"
	     "# (a b x y back guide start leftstick rightstick leftshoulder rightshoulder dpup dpdown dpleft dpright).\n";
	for (int i = 0; i < int(Button::Count); ++i) {
		auto it = c.keys.find(Button(i));
		put(std::string("key.") + kButtons[i].id, it == c.keys.end() ? "" : join_list(it->second));
	}
	for (int i = 0; i < int(Button::Count); ++i) {
		auto it = c.pad.find(Button(i));
		put(std::string("pad.") + kButtons[i].id, it == c.pad.end() ? "" : join_list(it->second));
	}
	return s;
}

bool load_config(const std::string &path, Config &c, std::vector<std::string> *warnings)
{
	std::vector<uint8_t> bytes;
	if (!read_file(path, &bytes))
		return false;
	parse_ini(std::string(bytes.begin(), bytes.end()), c, warnings);
	return true;
}

bool save_config(const std::string &path, const Config &c, std::string *err)
{
	const std::string s = write_ini(c);
	return write_file_atomic(path, s.data(), s.size(), err);
}

ArgResult apply_arg(Config &c, ArgState &st, int argc, char **argv, int i)
{
	ArgResult r;
	const std::string a = argv[i];
	struct Map {
		const char *opt, *key;
	};
	// options with a value that map to a setting
	static const Map kValue[] = {
		{ "--rom", "rom" },       { "--lang", "lang" },     { "--scale", "scale" },
		{ "--filter", "filter" }, { "--fit", "fit" },       { "--volume", "volume" },
		{ "--shader", "shader" },
		{ "--bios-lang", "bios_lang" },
	};
	for (const Map &m : kValue) {
		if (a != m.opt)
			continue;
		r.handled = true;
		if (i + 1 >= argc) {
			r.ok = false;
			r.err = a + ": missing value";
			return r;
		}
		r.err = set_value(c, m.key, argv[i + 1]);
		r.ok = r.err.empty();
		r.consumed = 2;
		return r;
	}
	if (a == "--gfx" || a == "--hires") {
		r.handled = true;
		if (i + 1 >= argc) {
			r.ok = false;
			r.err = a + ": missing value";
			return r;
		}
		// the command line's packs are used for this run instead of the file's
		bool &cleared = a == "--gfx" ? st.gfx_given : st.hires_given;
		auto &list = a == "--gfx" ? c.gfx : c.hires;
		if (!cleared) {
			list.clear();
			cleared = true;
		}
		list.push_back({ argv[i + 1], true });
		r.consumed = 2;
		return r;
	}
	struct Flag {
		const char *opt, *key, *value;
	};
	static const Flag kFlags[] = {
		{ "--fullscreen", "fullscreen", "on" },   { "--windowed", "fullscreen", "off" },
		{ "--vsync", "vsync", "on" },             { "--no-vsync", "vsync", "off" },
		{ "--readable", "readable_code", "on" },  { "--original", "readable_code", "off" },
		{ "--hires-text", "hires_text", "on" },   { "--no-hires-text", "hires_text", "off" },
		{ "--edges", "edges", "on" },             { "--no-edges", "edges", "off" },
	};
	for (const Flag &f : kFlags) {
		if (a != f.opt)
			continue;
		r.handled = true;
		r.err = set_value(c, f.key, f.value);
		r.ok = r.err.empty();
		r.consumed = 1;
		return r;
	}
	return r;  // not a setting
}

std::string settings_usage()
{
	return "  --rom PATH                 the cartridge (remembered; or drop it on the window)\n"
	       "  --lang ja|CODE|FILE.json   language pack (ja = the ROM's text)\n"
	       "  --gfx PACK, --hires PACK   graphics / hi-res packs (repeat for more)\n"
	       "  --scale N                  1-8: window size and hi-res scale\n"
	       "  --filter none|nearest|epx  none = native 160x152 picture\n"
	       "  --shader none|NAME|FILE    picture shader: crt-hyllian, crt-lottes, lcd3x, dot,\n"
	       "                             scanlines-sine-abs, or a RetroArch .glsl/.glslp file\n"
	       "  --fit integer|aspect       --fullscreen | --windowed   --vsync | --no-vsync\n"
	       "  --volume 0-100             --bios-lang ja|en\n"
	       "  --readable | --original    readable game routines on/off (on with a language)\n"
	       "  --hires-text | --no-hires-text\n"
	       "  --edges | --no-edges       smooth edges where layers meet (hi-res, epx)\n";
}

} // namespace cf2app
