// SPDX-License-Identifier: MIT
#include "postfx.h"

#include <cstddef>
#include <cstring>
#include <vector>

// The little of OpenGL 2.1 used here, declared locally (no GL headers, no GL
// library to link: SDL_GL_GetProcAddress finds everything, the 1.1 functions too).
#if defined(_WIN32)
#define CF2_GLAPI __stdcall
#else
#define CF2_GLAPI
#endif

namespace cf2app {

namespace {

using GLuint = unsigned int;
using GLint = int;
using GLenum = unsigned int;
using GLsizei = int;
using GLfloat = float;
using GLboolean = unsigned char;
using GLchar = char;
using GLbitfield = unsigned int;
using GLsizeiptr = std::ptrdiff_t;

constexpr GLenum GL_VERTEX_SHADER = 0x8B31, GL_FRAGMENT_SHADER = 0x8B30, GL_COMPILE_STATUS = 0x8B81,
                 GL_LINK_STATUS = 0x8B82, GL_INFO_LOG_LENGTH = 0x8B84, GL_ACTIVE_UNIFORMS = 0x8B86,
                 GL_INT = 0x1404, GL_FLOAT = 0x1406, GL_SAMPLER_2D = 0x8B5E, GL_ARRAY_BUFFER = 0x8892,
                 GL_STATIC_DRAW = 0x88E4, GL_TEXTURE_2D = 0x0DE1, GL_TEXTURE0 = 0x84C0, GL_TEXTURE_MIN_FILTER = 0x2801,
                 GL_TEXTURE_MAG_FILTER = 0x2800, GL_TEXTURE_WRAP_S = 0x2802, GL_TEXTURE_WRAP_T = 0x2803,
                 GL_NEAREST = 0x2600, GL_LINEAR = 0x2601, GL_CLAMP_TO_EDGE = 0x812F, GL_RGBA8 = 0x8058,
                 GL_BGRA = 0x80E1, GL_UNSIGNED_INT_8_8_8_8_REV = 0x8367, GL_UNPACK_ALIGNMENT = 0x0CF5,
                 GL_UNPACK_ROW_LENGTH = 0x0CF2, GL_UNPACK_SKIP_ROWS = 0x0CF3, GL_UNPACK_SKIP_PIXELS = 0x0CF4,
                 GL_BLEND = 0x0BE2, GL_SCISSOR_TEST = 0x0C11, GL_DEPTH_TEST = 0x0B71, GL_CULL_FACE = 0x0B44,
                 GL_TRIANGLE_STRIP = 0x0005, GL_VERSION = 0x1F02, GL_RENDERER = 0x1F01,
                 GL_SHADING_LANGUAGE_VERSION = 0x8B8C;
constexpr GLboolean GL_TRUE = 1, GL_FALSE = 0;

// X(return type, name, parameters)
#define CF2_GL_FUNCS(X) \
	X(GLuint, glCreateShader, (GLenum)) \
	X(void, glShaderSource, (GLuint, GLsizei, const GLchar *const *, const GLint *)) \
	X(void, glCompileShader, (GLuint)) \
	X(void, glGetShaderiv, (GLuint, GLenum, GLint *)) \
	X(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
	X(void, glDeleteShader, (GLuint)) \
	X(GLuint, glCreateProgram, (void)) \
	X(void, glAttachShader, (GLuint, GLuint)) \
	X(void, glBindAttribLocation, (GLuint, GLuint, const GLchar *)) \
	X(void, glLinkProgram, (GLuint)) \
	X(void, glGetProgramiv, (GLuint, GLenum, GLint *)) \
	X(void, glGetProgramInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
	X(void, glDeleteProgram, (GLuint)) \
	X(void, glUseProgram, (GLuint)) \
	X(GLint, glGetUniformLocation, (GLuint, const GLchar *)) \
	X(GLint, glGetAttribLocation, (GLuint, const GLchar *)) \
	X(void, glGetActiveUniform, (GLuint, GLuint, GLsizei, GLsizei *, GLint *, GLenum *, GLchar *)) \
	X(void, glUniform1i, (GLint, GLint)) \
	X(void, glUniform1f, (GLint, GLfloat)) \
	X(void, glUniform2f, (GLint, GLfloat, GLfloat)) \
	X(void, glUniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat *)) \
	X(void, glGenBuffers, (GLsizei, GLuint *)) \
	X(void, glBindBuffer, (GLenum, GLuint)) \
	X(void, glBufferData, (GLenum, GLsizeiptr, const void *, GLenum)) \
	X(void, glDeleteBuffers, (GLsizei, const GLuint *)) \
	X(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) \
	X(void, glEnableVertexAttribArray, (GLuint)) \
	X(void, glDisableVertexAttribArray, (GLuint)) \
	X(void, glVertexAttrib4f, (GLuint, GLfloat, GLfloat, GLfloat, GLfloat)) \
	X(void, glActiveTexture, (GLenum)) \
	X(void, glGenTextures, (GLsizei, GLuint *)) \
	X(void, glDeleteTextures, (GLsizei, const GLuint *)) \
	X(void, glBindTexture, (GLenum, GLuint)) \
	X(void, glTexParameteri, (GLenum, GLenum, GLint)) \
	X(void, glTexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
	X(void, glTexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *)) \
	X(void, glPixelStorei, (GLenum, GLint)) \
	X(void, glViewport, (GLint, GLint, GLsizei, GLsizei)) \
	X(void, glEnable, (GLenum)) \
	X(void, glDisable, (GLenum)) \
	X(void, glColorMask, (GLboolean, GLboolean, GLboolean, GLboolean)) \
	X(void, glDrawArrays, (GLenum, GLint, GLsizei)) \
	X(const unsigned char *, glGetString, (GLenum))

// Attribute slots: VertexCoord is 0 (some drivers draw nothing unless 0 is an array).
constexpr GLuint kAttrVertex = 0, kAttrTex = 1, kAttrColor = 2;

} // namespace

struct PostFx::Gl {
#define CF2_GL_MEMBER(ret, name, args) ret(CF2_GLAPI *name) args = nullptr;
	CF2_GL_FUNCS(CF2_GL_MEMBER)
#undef CF2_GL_MEMBER

	struct Uniform {
		GLint loc = -1;
		GLenum type = 0;
	};
	std::map<std::string, Uniform> uniforms;  // the linked program's active uniforms

	bool load(std::string *missing)
	{
#define CF2_GL_LOAD(ret, name, args) \
	name = reinterpret_cast<ret(CF2_GLAPI *) args>(SDL_GL_GetProcAddress(#name)); \
	if (!name) { \
		*missing = #name; \
		return false; \
	}
		CF2_GL_FUNCS(CF2_GL_LOAD)
#undef CF2_GL_LOAD
		return true;
	}

	GLuint compile(GLenum stage, const std::string &src, std::string *err)
	{
		const GLuint sh = glCreateShader(stage);
		const GLchar *p = src.c_str();
		glShaderSource(sh, 1, &p, nullptr);
		glCompileShader(sh);
		GLint ok = 0, n = 0;
		glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
		if (!ok) {
			glGetShaderiv(sh, GL_INFO_LOG_LENGTH, &n);
			std::string log(size_t(n > 1 ? n : 1), '\0');
			glGetShaderInfoLog(sh, GLsizei(log.size()), nullptr, log.data());
			*err = std::string(stage == GL_VERTEX_SHADER ? "vertex" : "fragment") + " stage: " + log.c_str();
			glDeleteShader(sh);
			return 0;
		}
		return sh;
	}

	void set(const std::string &name, GLfloat x, GLfloat y) const
	{
		auto it = uniforms.find(name);
		if (it != uniforms.end())
			glUniform2f(it->second.loc, x, y);
	}
	void set(const std::string &name, double v) const
	{
		auto it = uniforms.find(name);
		if (it == uniforms.end())
			return;
		if (it->second.type == GL_INT)
			glUniform1i(it->second.loc, GLint(v));
		else if (it->second.type == GL_FLOAT)
			glUniform1f(it->second.loc, GLfloat(v));
	}
};

PostFx::PostFx() : gl(std::make_unique<Gl>()) {}

PostFx::~PostFx()
{
	// GL objects die with the renderer's context; detach() is for an orderly end
}

bool PostFx::current()
{
	if (SDL_GL_GetCurrentContext() == m_ctx)
		return true;
	return SDL_GL_MakeCurrent(m_win, m_ctx);
}

bool PostFx::attach(SDL_Renderer *ren, std::string *err)
{
	detach();
	const char *name = SDL_GetRendererName(ren);
	if (!name || std::strcmp(name, "opengl") != 0) {
		*err = std::string("shaders need the OpenGL renderer (this one is ") + (name ? name : "?") + ")";
		return false;
	}
	SDL_FlushRenderer(ren);
	m_ctx = SDL_GL_GetCurrentContext();
	m_win = SDL_GL_GetCurrentWindow();
	if (!m_ctx || !m_win) {
		*err = "no OpenGL context";
		return false;
	}
	std::string missing;
	if (!gl->load(&missing)) {
		*err = "OpenGL 2.1 is needed for shaders (" + missing + " missing)";
		return false;
	}
	auto str = [&](GLenum e) {
		const unsigned char *s = gl->glGetString(e);
		return s ? std::string(reinterpret_cast<const char *>(s)) : std::string("?");
	};
	m_info = "OpenGL " + str(GL_VERSION) + ", GLSL " + str(GL_SHADING_LANGUAGE_VERSION) + ", " + str(GL_RENDERER);
	// a quad over the whole viewport: VertexCoord (x, y, 0, 1) and TexCoord (u, v),
	// v = 0 at the picture's top row, as RetroArch has them
	const GLfloat quad[] = {
		0, 0, 0, 1, 0, 1,  //
		1, 0, 0, 1, 1, 1,  //
		0, 1, 0, 1, 0, 0,  //
		1, 1, 0, 1, 1, 0,
	};
	gl->glGenBuffers(1, &m_vbo);
	gl->glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
	gl->glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(sizeof quad), quad, GL_STATIC_DRAW);
	gl->glBindBuffer(GL_ARRAY_BUFFER, 0);
	gl->glGenTextures(1, &m_tex);
	m_ren = ren;
	return true;
}

void PostFx::detach()
{
	if (!m_ren)
		return;
	SDL_FlushRenderer(m_ren);
	if (current()) {
		if (m_prog)
			gl->glDeleteProgram(m_prog);
		if (m_tex)
			gl->glDeleteTextures(1, &m_tex);
		if (m_vbo)
			gl->glDeleteBuffers(1, &m_vbo);
	}
	m_prog = m_tex = m_vbo = 0;
	m_tex_w = m_tex_h = 0;
	gl->uniforms.clear();
	m_shader = Shader();
	m_ren = nullptr;
	m_ctx = nullptr;
	m_win = nullptr;
}

bool PostFx::ready() const { return m_ren && m_prog; }

void PostFx::unload()
{
	if (m_ren && m_prog) {
		SDL_FlushRenderer(m_ren);
		if (current())
			gl->glDeleteProgram(m_prog);
	}
	m_prog = 0;
	gl->uniforms.clear();
	m_shader = Shader();
}

bool PostFx::load(const Shader &s, std::string *err)
{
	if (!m_ren) {
		*err = "no OpenGL renderer";
		return false;
	}
	SDL_FlushRenderer(m_ren);
	if (!current()) {
		*err = std::string("OpenGL context: ") + SDL_GetError();
		return false;
	}
	const GLuint vs = gl->compile(GL_VERTEX_SHADER, s.vertex, err);
	if (!vs)
		return false;
	const GLuint fs = gl->compile(GL_FRAGMENT_SHADER, s.fragment, err);
	if (!fs) {
		gl->glDeleteShader(vs);
		return false;
	}
	const GLuint prog = gl->glCreateProgram();
	gl->glAttachShader(prog, vs);
	gl->glAttachShader(prog, fs);
	gl->glBindAttribLocation(prog, kAttrVertex, "VertexCoord");
	gl->glBindAttribLocation(prog, kAttrTex, "TexCoord");
	gl->glBindAttribLocation(prog, kAttrColor, "COLOR");
	gl->glLinkProgram(prog);
	gl->glDeleteShader(vs);
	gl->glDeleteShader(fs);
	GLint ok = 0;
	gl->glGetProgramiv(prog, GL_LINK_STATUS, &ok);
	if (!ok) {
		GLint n = 0;
		gl->glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &n);
		std::string log(size_t(n > 1 ? n : 1), '\0');
		gl->glGetProgramInfoLog(prog, GLsizei(log.size()), nullptr, log.data());
		*err = std::string("link: ") + log.c_str();
		gl->glDeleteProgram(prog);
		return false;
	}
	if (m_prog)
		gl->glDeleteProgram(m_prog);
	m_prog = prog;
	m_shader = s;
	m_values.clear();
	gl->uniforms.clear();
	GLint count = 0;
	gl->glGetProgramiv(prog, GL_ACTIVE_UNIFORMS, &count);
	for (GLint i = 0; i < count; ++i) {
		GLchar name[256];
		GLsizei len = 0;
		GLint size = 0;
		GLenum type = 0;
		gl->glGetActiveUniform(prog, GLuint(i), sizeof name, &len, &size, &type, name);
		std::string n(name, size_t(len));
		if (const size_t b = n.find('['); b != std::string::npos)
			n = n.substr(0, b);
		gl->uniforms[n] = { gl->glGetUniformLocation(prog, n.c_str()), type };
	}
	// every sampler reads the picture (texture unit 0)
	gl->glUseProgram(prog);
	for (const auto &[n, u] : gl->uniforms)
		if (u.type == GL_SAMPLER_2D)
			gl->glUniform1i(u.loc, 0);
	gl->glUseProgram(0);
	return true;
}

bool PostFx::draw(const uint32_t *px, int w, int h, int x, int y, int dw, int dh, int out_h, uint64_t frame)
{
	if (!ready() || w <= 0 || h <= 0 || dw <= 0 || dh <= 0)
		return false;
	SDL_FlushRenderer(m_ren);  // what SDL queued (the clear) goes first
	if (!current())
		return false;
	Gl &g = *gl;
	g.glActiveTexture(GL_TEXTURE0);
	g.glBindTexture(GL_TEXTURE_2D, m_tex);
	g.glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
	g.glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
	g.glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
	g.glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
	const GLint filter = m_shader.linear ? GL_LINEAR : GL_NEAREST;
	g.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
	g.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
	if (w != m_tex_w || h != m_tex_h) {
		g.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		g.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		g.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, px);
		m_tex_w = w;
		m_tex_h = h;
	} else {
		g.glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, px);
	}

	g.glViewport(x, out_h - (y + dh), dw, dh);
	g.glDisable(GL_BLEND);
	g.glDisable(GL_SCISSOR_TEST);
	g.glDisable(GL_DEPTH_TEST);
	g.glDisable(GL_CULL_FACE);
	g.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);  // the picture's X byte is not alpha
	g.glUseProgram(m_prog);

	static const GLfloat mvp[16] = { 2, 0, 0, 0, 0, 2, 0, 0, 0, 0, -1, 0, -1, -1, 0, 1 };  // ortho 0..1
	if (auto it = g.uniforms.find("MVPMatrix"); it != g.uniforms.end())
		g.glUniformMatrix4fv(it->second.loc, 1, GL_FALSE, mvp);
	const GLfloat fw = GLfloat(w), fh = GLfloat(h);
	for (const char *n : { "TextureSize", "InputSize", "OrigTextureSize", "OrigInputSize" })
		g.set(n, fw, fh);
	g.set("OutputSize", GLfloat(dw), GLfloat(dh));
	g.set("FrameDirection", 1.0);
	g.set("FrameCount", double(frame % 100000000ull));
	for (const ShaderParam &p : m_shader.params) {
		auto v = m_values.find(p.name);
		g.set(p.name, double(v != m_values.end() ? v->second : m_shader.default_value(p)));
	}

	g.glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
	const GLsizei stride = GLsizei(6 * sizeof(GLfloat));
	g.glEnableVertexAttribArray(kAttrVertex);
	g.glVertexAttribPointer(kAttrVertex, 4, GL_FLOAT, GL_FALSE, stride, nullptr);
	g.glEnableVertexAttribArray(kAttrTex);
	g.glVertexAttribPointer(kAttrTex, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(4 * sizeof(GLfloat)));
	g.glVertexAttrib4f(kAttrColor, 1, 1, 1, 1);
	g.glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

	// leave GL as SDL's renderer expects it (it sets the rest again after a flush)
	g.glDisableVertexAttribArray(kAttrVertex);
	g.glDisableVertexAttribArray(kAttrTex);
	g.glBindBuffer(GL_ARRAY_BUFFER, 0);
	g.glUseProgram(0);
	g.glBindTexture(GL_TEXTURE_2D, 0);
	g.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	SDL_FlushRenderer(m_ren);  // resets SDL's cached GL state
	return true;
}

} // namespace cf2app
