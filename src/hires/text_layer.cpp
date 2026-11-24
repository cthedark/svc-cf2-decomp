// SPDX-License-Identifier: MIT
#include "text_layer.h"

#include "game/l10n_json.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace cf2::hires::text {

namespace {

bool file_exists(const std::string &p)
{
	std::ifstream f(p, std::ios::binary);
	return bool(f);
}

std::string dir_of(const std::string &p)
{
	const size_t s = p.find_last_of("/\\");
	return s == std::string::npos ? "." : p.substr(0, s);
}

// One Scale2x (EPX) step on a 1-bit mask; outside pixels count as no ink.
std::vector<uint8_t> scale2x(const std::vector<uint8_t> &in, int w, int h)
{
	auto at = [&](int x, int y) -> uint8_t { return x < 0 || y < 0 || x >= w || y >= h ? 0 : in[size_t(y * w + x)]; };
	std::vector<uint8_t> out(size_t(4 * w * h));
	for (int y = 0; y < h; ++y)
		for (int x = 0; x < w; ++x) {
			const uint8_t p = at(x, y), a = at(x, y - 1), b = at(x + 1, y), c = at(x - 1, y), d = at(x, y + 1);
			const uint8_t e0 = (c == a && c != d && a != b) ? a : p;
			const uint8_t e1 = (a == b && a != c && b != d) ? b : p;
			const uint8_t e2 = (d == c && d != b && c != a) ? c : p;
			const uint8_t e3 = (b == d && b != a && d != c) ? d : p;
			const size_t o = size_t(2 * y * 2 * w + 2 * x);
			out[o] = e0;
			out[o + 1] = e1;
			out[o + size_t(2 * w)] = e2;
			out[o + size_t(2 * w) + 1] = e3;
		}
	return out;
}

} // namespace

std::vector<uint8_t> scale_mask(const std::vector<uint8_t> &in, int w, int h, int n)
{
	if (n == 2 || n == 4 || n == 8) {
		std::vector<uint8_t> m = in;
		for (int s = 1; s < n; s *= 2) {
			m = scale2x(m, w, h);
			w *= 2;
			h *= 2;
		}
		return m;
	}
	std::vector<uint8_t> out(size_t(w * n * h * n));
	for (int y = 0; y < h * n; ++y)
		for (int x = 0; x < w * n; ++x)
			out[size_t(y * w * n + x)] = in[size_t((y / n) * w + x / n)];
	return out;
}

void Layer::add_font(HiFont f)
{
	m_fonts.push_back(std::move(f));
	std::stable_sort(m_fonts.begin(), m_fonts.end(), [](const HiFont &a, const HiFont &b) { return a.scale() > b.scale(); });
}

std::string Layer::find_font(const std::string &pack_path, const std::string &name, std::string *tried)
{
	const std::string dir = dir_of(pack_path);
	std::vector<std::string> tries;
	if (name.find('/') != std::string::npos || name.find(".hexhi") != std::string::npos)
		tries.push_back(dir + "/" + name);
	else
		tries = { dir + "/../third_party/" + name + "/" + name + ".hexhi", dir + "/" + name + ".hexhi" };
	for (const std::string &t : tries)
		if (file_exists(t))
			return t;
	if (tried)
		*tried = tries[0];
	return {};
}

bool Layer::load_pack(const std::string &pack_path, std::string *err)
{
	std::ifstream f(pack_path, std::ios::binary);
	if (!f) {
		if (err)
			*err = "cannot open language file " + pack_path;
		return false;
	}
	std::stringstream ss;
	ss << f.rdbuf();
	game::l10n::Json doc;
	std::string e;
	if (!game::l10n::parse_json(ss.str(), doc, &e)) {
		if (err)
			*err = pack_path + ": " + e;
		return false;
	}
	std::vector<std::string> names;
	bool by_default = false;
	if (const game::l10n::Json *list = doc.get("hires_fonts")) {
		if (list->type != game::l10n::Json::Array) {
			if (err)
				*err = pack_path + ": \"hires_fonts\" must be a list of font names";
			return false;
		}
		for (const game::l10n::Json &n : list->array) {
			if (n.type != game::l10n::Json::String) {
				if (err)
					*err = pack_path + ": \"hires_fonts\" must be a list of font names";
				return false;
			}
			names.push_back(n.string);
		}
	} else {
		names.push_back("cf2hi16");
		by_default = true;
	}
	for (const std::string &n : names) {
		std::string tried;
		const std::string path = find_font(pack_path, n, &tried);
		if (path.empty()) {
			if (by_default)
				continue;
			if (err)
				*err = pack_path + ": hi-res font '" + n + "' not found (tried " + tried + ")";
			return false;
		}
		HiFont hf;
		if (!hf.load(path, err))
			return false;
		add_font(std::move(hf));
	}
	return true;
}

const HiGlyph *Layer::pick(char32_t cp, int scale, int &factor) const
{
	for (const HiFont &f : m_fonts) {
		if (f.scale() > scale || scale % f.scale())
			continue;
		if (const HiGlyph *g = f.find(cp)) {
			factor = scale / f.scale();
			return g;
		}
	}
	return nullptr;
}

bool Layer::tile(uint16_t tile, const uint8_t *bytes, int scale, uint8_t *out) const
{
	if (!enabled || scale < 2)
		return false;
	Hit h;
	if (!records().find(tile, bytes, h) || h.run->paper == h.run->ink)
		return false;
	// Only a cell that shows ink of its run is redrawn: a cell of paper alone
	// may have been cleared by the game to the same bytes (a stale record).
	bool ink = false;
	for (int row = 0; row < 8 && !ink; ++row) {
		const uint16_t bits = uint16_t(bytes[2 * row] | bytes[2 * row + 1] << 8);
		for (int px = 0; px < 8; ++px)
			if (((bits >> (14 - 2 * px)) & 3) == h.run->ink) {
				ink = true;
				break;
			}
	}
	if (!ink)
		return false;
	draw_cell(*h.run, h.cell, scale, out);
	return true;
}

void Layer::draw_cell(const Run &run, int cell, int n, uint8_t *out) const
{
	const int size = 8 * n;
	std::fill(out, out + size * size, run.paper);
	const int cell_x = cell * size;  // the cell's left edge, hi-res pixels from the run's start
	auto plot = [&](int x, int y, int f) {  // an f x f block at run-relative hi-res (x, y)
		for (int yy = y; yy < y + f; ++yy) {
			if (yy < 0 || yy >= size)
				continue;
			for (int xx = x - cell_x; xx < x - cell_x + f; ++xx)
				if (xx >= 0 && xx < size)
					out[yy * size + xx] = run.ink;
		}
	};
	for (const GlyphRec &g : run.glyphs) {
		int f = 1;
		if (const HiGlyph *hg = pick(g.cp, n, f)) {
			// centred in the native advance box (scaled); a mark (advance 0) at the pen
			const int box = g.advance * n;
			const int x0 = g.x * n + (g.advance ? (box - hg->advance * f) / 2 : 0) + hg->left * f;
			const int x1 = x0 + hg->width * f;
			if (x1 <= cell_x || x0 >= cell_x + size)
				continue;
			for (int r = 0; r < int(hg->rows.size()); ++r)
				for (int c = 0; c < hg->width; ++c)
					if (hg->ink(c, r))
						plot(x0 + c * f, (hg->top + r) * f, f);
			continue;
		}
		// no hi-res glyph: the native one, its mask upscaled
		const game::font::Glyph *ng = m_native ? m_native->find(g.cp) : nullptr;
		if (!ng || !ng->width)
			continue;
		const int x0 = (g.x + ng->left) * n;
		if (x0 + ng->width * n <= cell_x || x0 >= cell_x + size)
			continue;
		std::vector<uint8_t> mask(size_t(ng->width * 8));
		for (int r = 0; r < 8; ++r)
			for (int c = 0; c < ng->width; ++c)
				mask[size_t(r * ng->width + c)] = (ng->rows[size_t(r)] >> (15 - c)) & 1;
		const std::vector<uint8_t> big = scale_mask(mask, ng->width, 8, n);
		const int bw = ng->width * n;
		for (int y = 0; y < 8 * n; ++y)
			for (int x = 0; x < bw; ++x)
				if (big[size_t(y * bw + x)])
					plot(x0 + x, y, 1);
	}
}

} // namespace cf2::hires::text
