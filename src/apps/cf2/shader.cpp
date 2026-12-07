// SPDX-License-Identifier: MIT
#include "shader.h"

#include "fileutil.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <system_error>

namespace cf2app {

namespace {

namespace fs = std::filesystem;

std::string trim(const std::string &s)
{
	size_t a = 0, b = s.size();
	while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n'))
		++a;
	while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n'))
		--b;
	return s.substr(a, b - a);
}

std::string unquote(std::string s)
{
	s = trim(s);
	if (s.size() >= 2 && s.front() == '"' && s.back() == '"')
		s = s.substr(1, s.size() - 2);
	return s;
}

bool parse_float(const std::string &s, float *out)
{
	const std::string t = trim(s);
	char *end = nullptr;
	const float f = std::strtof(t.c_str(), &end);
	if (t.empty() || *end)
		return false;
	*out = f;
	return true;
}

bool read_text(const std::string &path, std::string *out)
{
	std::vector<uint8_t> bytes;
	if (!read_file(path, &bytes))
		return false;
	out->assign(bytes.begin(), bytes.end());
	return true;
}

std::string lower(std::string s)
{
	for (char &c : s)
		if (c >= 'A' && c <= 'Z')
			c = char(c - 'A' + 'a');
	return s;
}

} // namespace

float Shader::default_value(const ShaderParam &p) const
{
	auto it = preset.find(p.name);
	return it == preset.end() ? p.def : it->second;
}

std::vector<ShaderParam> parse_shader_params(const std::string &src)
{
	std::vector<ShaderParam> out;
	std::stringstream ss(src);
	std::string line;
	while (std::getline(ss, line)) {
		std::string t = trim(line);
		if (t.rfind("#pragma", 0) != 0)
			continue;
		t = trim(t.substr(7));
		if (t.rfind("parameter", 0) != 0)
			continue;
		t = trim(t.substr(9));
		ShaderParam p;
		const size_t sp = t.find_first_of(" \t");
		if (sp == std::string::npos)
			continue;
		p.name = t.substr(0, sp);
		t = trim(t.substr(sp));
		if (t.empty() || t[0] != '"')
			continue;
		const size_t q = t.find('"', 1);
		if (q == std::string::npos)
			continue;
		p.label = trim(t.substr(1, q - 1));
		std::stringstream nums(t.substr(q + 1));
		std::vector<float> v;
		std::string n;
		while (nums >> n) {
			float f;
			if (!parse_float(n, &f))
				break;
			v.push_back(f);
		}
		if (v.size() < 3)
			continue;
		p.def = v[0];
		p.min = v[1];
		p.max = v[2];
		p.step = v.size() > 3 ? v[3] : 0.0f;
		if (p.label.empty())
			p.label = p.name;
		if (std::none_of(out.begin(), out.end(), [&](const ShaderParam &o) { return o.name == p.name; }))
			out.push_back(p);
	}
	return out;
}

std::string shader_stage_source(const std::string &src, bool vertex)
{
	const std::string defs = std::string("#define ") + (vertex ? "VERTEX" : "FRAGMENT") + "\n#define PARAMETER_UNIFORM\n";
	size_t pos = 0;
	while (pos < src.size()) {
		size_t eol = src.find('\n', pos);
		if (eol == std::string::npos)
			eol = src.size();
		if (trim(src.substr(pos, eol - pos)).rfind("#version", 0) == 0) {
			const size_t after = eol < src.size() ? eol + 1 : eol;
			return src.substr(0, after) + (eol < src.size() ? "" : "\n") + defs + src.substr(after);
		}
		pos = eol + 1;
	}
	return "#version 120\n" + defs + src;
}

bool load_shader(const std::string &path, Shader *out, std::string *err)
{
	Shader s;
	s.path = path;
	s.name = u8string(u8path(path).stem());
	std::string glsl_path = path;
	if (lower(u8string(u8path(path).extension())) == ".glslp") {
		std::string text;
		if (!read_text(path, &text)) {
			*err = "cannot read " + path;
			return false;
		}
		std::map<std::string, std::string> kv;
		std::stringstream ss(text);
		std::string line;
		while (std::getline(ss, line)) {
			const size_t hash = line.find('#');
			if (hash != std::string::npos)
				line = line.substr(0, hash);
			const size_t eq = line.find('=');
			if (eq == std::string::npos)
				continue;
			kv[trim(line.substr(0, eq))] = unquote(line.substr(eq + 1));
		}
		if (kv.count("shaders") && kv["shaders"] != "1") {
			*err = s.name + ": presets with " + kv["shaders"] + " passes are not supported (only one pass)";
			return false;
		}
		if (!kv.count("shader0") || kv["shader0"].empty()) {
			*err = s.name + ": the preset names no shader0";
			return false;
		}
		glsl_path = u8string((u8path(path).parent_path() / u8path(kv["shader0"])).lexically_normal());
		s.linear = kv.count("filter_linear0") && (kv["filter_linear0"] == "true" || kv["filter_linear0"] == "1");
		// parameter values: any other key that parses as a number (checked against
		// the shader's parameters below)
		for (const auto &[k, v] : kv) {
			float f;
			if (k != "shaders" && parse_float(v, &f))
				s.preset[k] = f;
		}
	}
	std::string src;
	if (!read_text(glsl_path, &src)) {
		*err = "cannot read " + glsl_path;
		return false;
	}
	if (src.find("#pragma stage") != std::string::npos) {
		*err = s.name + ": a slang (Vulkan) shader; cf2 runs GLSL shaders";
		return false;
	}
	if (src.find("defined(VERTEX)") == std::string::npos && src.find("defined VERTEX") == std::string::npos &&
	    src.find("ifdef VERTEX") == std::string::npos) {
		*err = s.name + ": not a RetroArch GLSL shader (no VERTEX section)";
		return false;
	}
	s.params = parse_shader_params(src);
	for (auto it = s.preset.begin(); it != s.preset.end();)
		it = std::any_of(s.params.begin(), s.params.end(), [&](const ShaderParam &p) { return p.name == it->first; })
		         ? std::next(it)
		         : s.preset.erase(it);
	s.vertex = shader_stage_source(src, true);
	s.fragment = shader_stage_source(src, false);
	*out = std::move(s);
	return true;
}

std::vector<ShaderChoice> list_shaders(const std::vector<std::string> &dirs)
{
	std::vector<ShaderChoice> out;
	std::error_code ec;
	for (const std::string &d : dirs) {
		const fs::path dir = u8path(d);
		if (d.empty() || !fs::is_directory(dir, ec))
			continue;
		std::vector<fs::path> files;
		for (const auto &e : fs::directory_iterator(dir, ec)) {
			const std::string ext = lower(u8string(e.path().extension()));
			if (ext == ".glsl" || ext == ".glslp")
				files.push_back(e.path());
		}
		// presets first, so a .glslp wins over the .glsl it names
		std::sort(files.begin(), files.end(), [](const fs::path &a, const fs::path &b) {
			const bool pa = lower(u8string(a.extension())) == ".glslp", pb = lower(u8string(b.extension())) == ".glslp";
			return pa != pb ? pa : a < b;
		});
		for (const fs::path &f : files) {
			const std::string name = u8string(f.stem());
			if (std::none_of(out.begin(), out.end(), [&](const ShaderChoice &c) { return c.name == name; }))
				out.push_back({ name, u8string(f) });
		}
	}
	std::sort(out.begin(), out.end(), [](const ShaderChoice &a, const ShaderChoice &b) { return a.name < b.name; });
	return out;
}

} // namespace cf2app
