// SPDX-License-Identifier: MIT
// cf2 app: picture shaders (CRT, LCD, scanlines) in RetroArch's GLSL format,
// the part without SDL or OpenGL: reading .glsl / .glslp files, their
// "#pragma parameter" lines, and the vertex/fragment sources to compile.
// postfx.cpp runs them; docs/playing.md, "Shaders", is the player's guide.
//
// A .glsl file holds both stages: the vertex stage is compiled with VERTEX
// defined and the fragment stage with FRAGMENT, both with PARAMETER_UNIFORM so
// the parameters are uniforms the menu can change. A .glslp preset may name one
// .glsl (shaders = 1), its filtering, and parameter values; presets with more
// passes are not supported.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace cf2app {

struct ShaderParam {
	std::string name, label;
	float def = 0, min = 0, max = 0, step = 0;
	bool operator==(const ShaderParam &) const = default;
};

struct Shader {
	std::string name;   // the file's stem: crt-hyllian, lcd3x, ...
	std::string path;   // the .glsl or .glslp chosen
	std::string vertex, fragment;  // sources ready to compile
	std::vector<ShaderParam> params;
	std::map<std::string, float> preset;  // values a .glslp sets
	bool linear = false;  // sample the picture with linear filtering (filter_linear0)

	// Default value of a parameter, after the preset's.
	float default_value(const ShaderParam &p) const;
};

// "#pragma parameter NAME "Label" default min max [step]" lines, in file order.
std::vector<ShaderParam> parse_shader_params(const std::string &src);

// One stage's source: the defines go after the file's #version line (or a
// "#version 120" is added when there is none).
std::string shader_stage_source(const std::string &src, bool vertex);

// Reads a .glsl or a one-pass .glslp.
bool load_shader(const std::string &path, Shader *out, std::string *err);

// Shaders found in `dirs` (*.glsl and *.glslp), by name; a name found in an
// earlier folder hides the same name in a later one. A .glslp hides the .glsl
// of the same name in the same folder.
struct ShaderChoice {
	std::string name, path;
};
std::vector<ShaderChoice> list_shaders(const std::vector<std::string> &dirs);

// The settings key of a shader parameter: "crt-hyllian.MASK_INTENSITY".
inline std::string shader_param_key(const std::string &shader, const std::string &param)
{
	return shader + "." + param;
}

} // namespace cf2app
