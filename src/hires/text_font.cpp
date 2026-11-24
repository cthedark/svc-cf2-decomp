// SPDX-License-Identifier: MIT
#include "text_font.h"

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace cf2::hires::text {

namespace {

bool to_int(const std::string &s, int base, long long &out)
{
	if (s.empty())
		return false;
	char *end = nullptr;
	out = std::strtoll(s.c_str(), &end, base);
	return end && *end == 0;
}

} // namespace

bool HiFont::parse(const std::string &text, std::string *err)
{
	std::istringstream in(text);
	std::string line;
	int n = 0;
	auto fail = [&](const char *what) {
		if (err)
			*err = "line " + std::to_string(n) + ": " + what;
		return false;
	};
	while (std::getline(in, line)) {
		++n;
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		if (line.rfind("# name:", 0) == 0) {
			m_name = line.substr(7);
			while (!m_name.empty() && m_name.front() == ' ')
				m_name.erase(m_name.begin());
			continue;
		}
		if (line.rfind("# scale:", 0) == 0) {
			long long s = 0;
			std::string v = line.substr(8);
			while (!v.empty() && v.front() == ' ')
				v.erase(v.begin());
			if (!to_int(v, 10, s) || s < 1 || s > 4)
				return fail("scale must be 1-4");
			m_scale = int(s);
			continue;
		}
		if (line.empty() || line[0] == '#')
			continue;
		std::vector<std::string> f;
		std::stringstream ss(line);
		std::string part;
		while (std::getline(ss, part, ':'))
			f.push_back(part);
		if (f.size() == 5)
			f.emplace_back();  // a blank glyph: "CP:ADV:LEFT:TOP:0:"
		if (f.size() != 6)
			return fail("expected CODEPOINT:ADVANCE:LEFT:TOP:WIDTH:ROWS");
		long long cp = 0, adv = 0, left = 0, top = 0, width = 0;
		if (!to_int(f[0], 16, cp) || !to_int(f[1], 10, adv) || !to_int(f[2], 10, left) || !to_int(f[3], 10, top) ||
		    !to_int(f[4], 10, width))
			return fail("bad number");
		if (adv < 0 || adv > 64 || left < -32 || left > 32 || top < 0 || top >= 8 * m_scale || width < 0 || width > 32)
			return fail("value out of range");
		const size_t digits = size_t((width + 7) / 8 * 2);
		HiGlyph g;
		g.advance = int16_t(adv);
		g.left = int16_t(left);
		g.top = int16_t(top);
		g.width = uint8_t(width);
		if (digits) {
			if (f[5].size() % digits)
				return fail("row data is not a whole number of rows");
			for (size_t i = 0; i < f[5].size(); i += digits) {
				long long v = 0;
				if (!to_int(f[5].substr(i, digits), 16, v))
					return fail("bad row");
				g.rows.push_back(uint32_t(v) << (32 - 4 * digits));
			}
			if (g.top + int(g.rows.size()) > 8 * m_scale)
				return fail("glyph taller than the cell");
		}
		m_glyphs[char32_t(cp)] = std::move(g);
	}
	return true;
}

bool HiFont::load(const std::string &path, std::string *err)
{
	std::ifstream f(path, std::ios::binary);
	if (!f) {
		if (err)
			*err = "cannot open hi-res font " + path;
		return false;
	}
	std::stringstream ss;
	ss << f.rdbuf();
	if (!parse(ss.str(), err)) {
		if (err)
			*err = path + ": " + *err;
		return false;
	}
	return true;
}

const HiGlyph *HiFont::find(char32_t cp) const
{
	const auto it = m_glyphs.find(cp);
	return it == m_glyphs.end() ? nullptr : &it->second;
}

} // namespace cf2::hires::text
