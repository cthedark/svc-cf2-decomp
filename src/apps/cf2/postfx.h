// SPDX-License-Identifier: MIT
// cf2 app: runs a picture shader (shader.h) on the game picture with OpenGL,
// inside SDL's "opengl" renderer. The renderer's queued drawing is flushed,
// the picture is drawn with our own GL program into the destination rectangle,
// and SDL_FlushRenderer's cached-state reset makes SDL set its own GL state again
// for what it draws next (the menu). Every GL function comes from
// SDL_GL_GetProcAddress, so cf2 does not link an OpenGL library.
#pragma once

#include "shader.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <map>
#include <memory>
#include <string>

namespace cf2app {

class PostFx {
public:
	PostFx();
	~PostFx();
	PostFx(const PostFx &) = delete;
	PostFx &operator=(const PostFx &) = delete;

	// Uses `ren`, which must be SDL's "opengl" renderer. false with *err otherwise.
	bool attach(SDL_Renderer *ren, std::string *err);
	// Frees the GL objects; call before the renderer is destroyed.
	void detach();
	bool attached() const { return m_ren != nullptr; }

	// Compiles and links `s`; on failure the old program stays (if any) and *err
	// holds the compiler's log.
	bool load(const Shader &s, std::string *err);
	void unload();
	bool ready() const;
	const Shader &shader() const { return m_shader; }

	// A parameter's value (the shader's default until set).
	void set_param(const std::string &name, float v) { m_values[name] = v; }

	// Draws `px` (w x h, XRGB8888 rows top to bottom) through the shader into the
	// rectangle (x, y, dw, dh) of the render output (pixels, top-left origin;
	// out_h = the output's height). Flushes the renderer first.
	bool draw(const uint32_t *px, int w, int h, int x, int y, int dw, int dh, int out_h, uint64_t frame);

	std::string gl_info() const { return m_info; }

private:
	struct Gl;
	std::unique_ptr<Gl> gl;
	SDL_Renderer *m_ren = nullptr;
	SDL_GLContext m_ctx = nullptr;
	SDL_Window *m_win = nullptr;
	unsigned m_prog = 0, m_tex = 0, m_vbo = 0;
	int m_tex_w = 0, m_tex_h = 0;
	Shader m_shader;
	std::map<std::string, float> m_values;
	std::string m_info;
	bool current();
};

} // namespace cf2app
