// SPDX-License-Identifier: MIT
// ROM-free tests of the cf2 app's settings, save files and timing (ctest app_*).
#include "config.h"
#include "fileutil.h"
#include "pacer.h"
#include "savefile.h"
#include "shader.h"

#include "../../../tests/test.h"

#include <filesystem>
#include <system_error>

using namespace cf2app;
namespace fs = std::filesystem;

namespace {

std::string scratch(const std::string &name)
{
	const fs::path d = fs::temp_directory_path() / "cf2-app-tests";
	std::error_code ec;
	fs::create_directories(d, ec);
	return u8string(d / u8path(name));
}

} // namespace

TEST_SUITE(app_config)
{
	Config c;
	c.rom = "/games/cf2 rom.ngc";
	c.lang = "ko";
	c.gfx = { { "/p/a", true }, { "/p/b", false } };
	c.hires = { { "/p/h", true } };
	c.scale = 3;
	c.filter = "epx";
	c.fullscreen = true;
	c.fit = "aspect";
	c.vsync = false;
	c.volume = 40;
	c.readable_code = true;
	c.hires_text = false;
	c.edges = true;
	c.shader = "crt-hyllian";
	c.shader_params["crt-hyllian.MASK_INTENSITY"] = 0.25f;
	c.shader_params["lcd3x.brighten_lcd"] = 6;
	c.bios_lang = "en";
	c.keys[Button::A] = { "Space", "Z" };
	c.pad[Button::Menu] = {};
	// round trip through the file text
	Config d;
	std::vector<std::string> w;
	parse_ini(write_ini(c), d, &w);
	CHECK(w.empty());
	CHECK(d == c);
	// bad values warn and keep the old value; unknown keys warn
	Config e;
	parse_ini("scale = 12\nfilter = blur\nvolume=50\nnonsense = 1\nkey.jump = Space\nno equals\n", e, &w);
	CHECK_EQ(e.scale, 4);
	CHECK(e.filter == "none");
	CHECK_EQ(e.volume, 50);
	CHECK_EQ(w.size(), size_t(5));
	// command line on top of the file: --gfx replaces the file's packs for this run
	Config f = c;
	ArgState st;
	const char *argv[] = { "cf2", "--gfx", "x", "--gfx", "y", "--scale", "2", "--no-vsync", "--frames", "5" };
	int i = 1;
	ArgResult r = apply_arg(f, st, 10, const_cast<char **>(argv), i);
	CHECK(r.handled && r.ok && r.consumed == 2);
	i += r.consumed;
	r = apply_arg(f, st, 10, const_cast<char **>(argv), i);
	i += r.consumed;
	r = apply_arg(f, st, 10, const_cast<char **>(argv), i);
	CHECK(r.ok);
	i += r.consumed;
	r = apply_arg(f, st, 10, const_cast<char **>(argv), i);
	CHECK(r.ok && r.consumed == 1);
	i += r.consumed;
	r = apply_arg(f, st, 10, const_cast<char **>(argv), i);
	CHECK(!r.handled);  // --frames is a run switch, not a setting
	CHECK_EQ(f.gfx.size(), size_t(2));
	CHECK(f.gfx[0].path == "x" && f.gfx[1].path == "y");
	CHECK_EQ(f.scale, 2);
	CHECK(!f.vsync);
	const char *bad[] = { "cf2", "--scale", "9" };
	r = apply_arg(f, st, 3, const_cast<char **>(bad), 1);
	CHECK(r.handled && !r.ok);
	// file round trip (atomic write) with a non-ASCII name
	const std::string p = scratch("\xec\x84\xa4\xec\xa0\x95 cf2.ini");
	std::string err;
	const bool saved = save_config(p, c, &err);
	if (!saved)
		std::fprintf(stderr, "save_config: %s\n", err.c_str());
	CHECK(saved);
	Config g;
	CHECK(load_config(p, g, &w));
	CHECK(g == c);
	std::error_code ec;
	CHECK(!fs::exists(u8path(p + ".tmp"), ec));
}

TEST_SUITE(app_save)
{
	std::vector<uint8_t> image(0x200000, 0xff);
	ngpc::FlashChip a;
	a.attach(image);
	// a game save: erase a block and program it
	const int blk = a.block_count() - 2;
	uint32_t s = 0, l = 0;
	a.block_range(blk, &s, &l);
	a.erase_block(blk);
	for (uint32_t i = 0; i < l; ++i)
		a.program(s + i, uint8_t(i * 7));
	const std::vector<uint8_t> file = encode_save(a);
	// same bytes as FlashChip::save_dirty, so other tools' --save files load
	const std::string p1 = scratch("a.sav");
	CHECK(a.save_dirty(p1));
	std::vector<uint8_t> theirs;
	CHECK(read_file(p1, &theirs));
	CHECK(theirs == file);
	ngpc::FlashChip b;
	b.attach(image);
	std::string err;
	CHECK(apply_save(file, b, &err));
	CHECK(b.data() == a.data());
	CHECK(b.dirty_blocks() == a.dirty_blocks());
	// damaged files change nothing
	ngpc::FlashChip c;
	c.attach(image);
	std::vector<uint8_t> cut(file.begin(), file.end() - 1);
	CHECK(!apply_save(cut, c, &err));
	std::vector<uint8_t> shifted = file;
	shifted[12] ^= 1;  // block offset no longer a block start
	CHECK(!apply_save(shifted, c, &err));
	CHECK(c.data() == image);
	// write_save keeps the previous file as .bak; load_save falls back to it
	const std::string p = scratch("b.sav");
	std::error_code ec;
	fs::remove(u8path(p), ec);
	fs::remove(u8path(p + ".bak"), ec);
	CHECK(write_save(p, file, &err));
	std::vector<uint8_t> file2 = file;
	file2[16] ^= 0x01;
	CHECK(write_save(p, file2, &err));
	std::vector<uint8_t> bak;
	CHECK(read_file(p + ".bak", &bak) && bak == file);
	{
		std::FILE *f = open_file(p, "wb");  // a damaged main file
		std::fwrite("NGPC", 1, 4, f);
		std::fclose(f);
	}
	ngpc::FlashChip d;
	d.attach(image);
	std::string used;
	CHECK(load_save(p, d, &used, &err));
	CHECK(used == p + ".bak");
	CHECK(d.data() == a.data());
	// no file at all: a new game
	ngpc::FlashChip e;
	e.attach(image);
	CHECK(load_save(scratch("none.sav"), e, &used, &err) && used.empty());
	// AutoSave waits for quiet frames, and not inside a flash command
	AutoSave as(3);
	as.reset(e);
	CHECK(!as.frame(e));
	e.erase_block(blk);
	CHECK(!as.frame(e));
	CHECK(as.busy());
	CHECK(!as.frame(e));
	CHECK(!as.frame(e));
	CHECK(as.frame(e));
	as.written();
	CHECK(!as.pending());
	CHECK(!as.frame(e));
}

TEST_SUITE(app_pacer)
{
	const uint64_t f = 16680000;  // about one NGPC frame
	Pacer p(f);
	p.start(1000);
	CHECK_EQ(p.due(999), 0);
	CHECK_EQ(p.due(1000), 1);
	p.done();
	CHECK_EQ(p.due(1000 + f / 2), 0);
	// a 144 Hz display: presents every 6.94 ms; over 1 s exactly as many frames as
	// at 60 Hz or with no VSync, about 59.95
	for (uint64_t present : { uint64_t(6944444), uint64_t(16666667), uint64_t(1000000) }) {
		Pacer q(f);
		q.start(0);
		int frames = 0;
		for (uint64_t t = 0; t < 1000000000ull; t += present)
			for (int n = q.due(t); n > 0; --n, ++frames)
				q.done();
		CHECK(frames >= 59 && frames <= 61);
	}
	// after a stall the clock restarts instead of running a burst
	Pacer r(f);
	r.start(0);
	CHECK_EQ(r.due(500000000ull), 1);
	CHECK_EQ(r.resyncs, uint64_t(1));
	CHECK(r.due(20000000ull + 500000000ull) == 2);
	// rate control: faster when the queue is long, slower when short, never > 0.5%
	CHECK(drc_ratio(9600, 9600) == 1.0f);
	CHECK(drc_ratio(19200, 9600) > 1.0f && drc_ratio(19200, 9600) <= 1.005f);
	CHECK(drc_ratio(0, 9600) < 1.0f && drc_ratio(0, 9600) >= 0.995f);
	CHECK(drc_ratio(1000000, 9600) <= 1.005f);
}

TEST_SUITE(app_crc)
{
	const uint8_t s[] = { '1', '2', '3', '4', '5', '6', '7', '8', '9' };
	CHECK_EQ(crc32(s, 9), 0xCBF43926u);  // the standard check value
}

TEST_SUITE(app_shader)
{
	// settings: shader names and parameters
	{
		Config c;
		std::vector<std::string> w;
		parse_ini("shader = dot\nshader_param.dot.gamma = 2.2\nshader_param.nodot = 1\nshader_param.dot.blend = x\n", c, &w);
		CHECK(c.shader == "dot");
		CHECK_EQ(c.shader_params.size(), size_t(1));
		CHECK(c.shader_params["dot.gamma"] == 2.2f);
		CHECK_EQ(w.size(), size_t(2));
		parse_ini("shader =\n", c, &w);
		CHECK(c.shader == "none");
	}
	// #pragma parameter lines
	const std::string src = "/* header */\n"
	                        "#version 120\n"
	                        "#pragma parameter MASK \"Mask strength\" 0.5 0.0 1.0 0.1\n"
	                        "  #pragma parameter  gamma \"Gamma\" 2.4 1 5\n"
	                        "#pragma parameter bad \"no numbers\"\n"
	                        "#pragma parameter MASK \"again\" 1 1 1 1\n"
	                        "#if defined(VERTEX)\nvoid main() {}\n#elif defined(FRAGMENT)\nvoid main() {}\n#endif\n";
	const auto ps = parse_shader_params(src);
	CHECK_EQ(ps.size(), size_t(2));
	if (ps.size() == 2) {
		CHECK(ps[0].name == "MASK" && ps[0].label == "Mask strength");
		CHECK(ps[0].def == 0.5f && ps[0].min == 0.0f && ps[0].max == 1.0f && ps[0].step == 0.1f);
		CHECK(ps[1].name == "gamma" && ps[1].step == 0.0f);
	}
	// stage sources: defines right after #version, or a #version first
	const std::string v = shader_stage_source(src, true);
	CHECK(v.find("#version 120\n#define VERTEX\n#define PARAMETER_UNIFORM\n") != std::string::npos);
	CHECK(v.find("/* header */") == 0);
	const std::string f = shader_stage_source("void main() {}\n", false);
	CHECK(f.rfind("#version 120\n#define FRAGMENT\n#define PARAMETER_UNIFORM\n", 0) == 0);

	// files: a .glsl, a one-pass preset, a multi-pass preset, listing
	const fs::path dir = u8path(scratch("shaders"));
	std::error_code ec;
	fs::remove_all(dir, ec);
	fs::create_directories(dir / "sub", ec);
	std::string e;
	CHECK(write_file_atomic(u8string(dir / "sub" / "crt.glsl"), src.data(), src.size(), &e));
	const std::string preset = "shaders = 1\nshader0 = \"sub/crt.glsl\"\nfilter_linear0 = true # smooth\nMASK = 0.2\nnot_a_param = 3\n";
	CHECK(write_file_atomic(u8string(dir / "soft.glslp"), preset.data(), preset.size(), &e));
	const std::string two = "shaders = 2\nshader0 = sub/crt.glsl\nshader1 = sub/crt.glsl\n";
	CHECK(write_file_atomic(u8string(dir / "two.glslp"), two.data(), two.size(), &e));
	const std::string slang = "#version 450\n#pragma stage vertex\n";
	CHECK(write_file_atomic(u8string(dir / "sub" / "vk.glsl"), slang.data(), slang.size(), &e));

	Shader s;
	CHECK(load_shader(u8string(dir / "sub" / "crt.glsl"), &s, &e));
	CHECK(s.name == "crt" && !s.linear && s.params.size() == 2 && s.preset.empty());
	CHECK(s.fragment.find("#define FRAGMENT") != std::string::npos);
	CHECK(load_shader(u8string(dir / "soft.glslp"), &s, &e));
	CHECK(s.name == "soft" && s.linear);
	CHECK_EQ(s.preset.size(), size_t(1));  // not_a_param is not one of the shader's
	if (!s.params.empty())
		CHECK(s.default_value(s.params[0]) == 0.2f);
	e.clear();
	CHECK(!load_shader(u8string(dir / "two.glslp"), &s, &e));
	CHECK(e.find("2 passes") != std::string::npos);
	CHECK(!load_shader(u8string(dir / "sub" / "vk.glsl"), &s, &e));
	CHECK(!load_shader(u8string(dir / "missing.glsl"), &s, &e));

	// listing: names from every folder, the first folder's wins
	const auto list = list_shaders({ u8string(dir), u8string(dir / "sub"), u8string(dir / "nowhere") });
	std::vector<std::string> names;
	for (const ShaderChoice &c : list)
		names.push_back(c.name);
	CHECK((names == std::vector<std::string>{ "crt", "soft", "two", "vk" }));
	fs::remove_all(dir, ec);
}
