// SPDX-License-Identifier: MIT
#include "record.h"

#include <cstring>

namespace cf2::hires {

namespace {

void copy_state(LineState &s, const ngpc::K2GE &k)
{
	const uint8_t *v = k.vram.data();
	std::memcpy(s.regs, v + 0x000, sizeof s.regs);
	std::memcpy(s.mono, v + 0x100, sizeof s.mono);
	std::memcpy(s.pal, v + 0x200, sizeof s.pal);
	std::memcpy(s.spr, v + 0x800, sizeof s.spr);
	std::memcpy(s.sprpal, v + 0xc00, sizeof s.sprpal);
	s.mode = v[0x7e2];
}

const uint8_t *drawn_chars(const ngpc::K2GE &k)
{
	return k.render_hook && k.render_hook->chars ? k.render_hook->chars : &k.vram[0x2000];
}

const uint8_t *cell_ptr(const ngpc::K2GE &k, int pc)
{
	if (!k.render_hook)
		return nullptr;
	const uint8_t *const *cells = k.render_hook->cell_chars[pc >> 10];
	return cells ? cells[pc & 1023] : nullptr;
}

int count_diff(const uint8_t *a, const uint8_t *b, size_t n)
{
	int d = 0;
	for (size_t i = 0; i < n; ++i)
		d += a[i] != b[i];
	return d;
}

} // namespace

const char *RecordStats::name(int cat)
{
	static const char *const names[kCats] = { "palette RAM", "scroll", "window", "other registers", "sprites",
	                                          "mono/mode", "character RAM", "drawn characters", "map RAM",
	                                          "override cells" };
	return cat >= 0 && cat < kCats ? names[cat] : "?";
}

void apply(VramView &v, const Change &c)
{
	switch (c.kind) {
	case Change::RawChar: std::memcpy(&v.raw[size_t(c.index) * 16], c.data.data(), 16); break;
	case Change::DrawnChar: std::memcpy(&v.drawn[size_t(c.index) * 16], c.data.data(), 16); break;
	case Change::MapEntry: std::memcpy(&v.map[size_t(c.index) * 2], c.data.data(), 2); break;
	case Change::Cell:
		v.cell_count += int(c.present) - int(v.has_cell[c.index]);
		v.has_cell[c.index] = c.present;
		if (c.present)
			v.cell[c.index] = c.data;
		break;
	}
}

void FrameRecord::snapshot(const ngpc::K2GE &k)
{
	std::memcpy(m_start.raw.data(), &k.vram[0x2000], 0x2000);
	std::memcpy(m_start.drawn.data(), drawn_chars(k), 0x2000);
	std::memcpy(m_start.map.data(), &k.vram[0x1000], 0x1000);
	m_start.cell_count = 0;
	const bool cells = k.render_hook && (k.render_hook->cell_chars[0] || k.render_hook->cell_chars[1]);
	if (cells || m_cell_ptr != std::array<const uint8_t *, 2048>{}) {
		for (int pc = 0; pc < 2048; ++pc) {
			const uint8_t *p = cell_ptr(k, pc);
			m_cell_ptr[size_t(pc)] = p;
			m_start.has_cell[size_t(pc)] = p != nullptr;
			if (p) {
				std::memcpy(m_start.cell[size_t(pc)].data(), p, 16);
				++m_start.cell_count;
			}
		}
	}
	m_cur = m_start;
}

void FrameRecord::count(int cat, int line, uint64_t units)
{
	if (!collect_stats)
		return;
	++m_stats.lines[cat];
	m_stats.units[cat] += units;
	if (!m_frame_has[cat]) {
		m_frame_has[cat] = true;
		++m_stats.frames_with[cat];
	}
	if (m_stats.first_frame[cat] < 0) {
		m_stats.first_frame[cat] = m_frame;
		m_stats.first_line[cat] = line;
	}
}

void FrameRecord::diff_chars(int line, const uint8_t *src, std::array<uint8_t, 0x2000> &cur, Change::Kind kind)
{
	if (std::memcmp(src, cur.data(), 0x2000) == 0)
		return;
	int n = 0;
	for (int s = 0; s < 512; ++s) {
		const uint8_t *t = src + s * 16;
		if (std::memcmp(t, &cur[size_t(s) * 16], 16) == 0)
			continue;
		Change c{ int16_t(line), kind, 0, uint16_t(s), {} };
		std::memcpy(c.data.data(), t, 16);
		std::memcpy(&cur[size_t(s) * 16], t, 16);
		m_log.push_back(c);
		++n;
	}
	count(kind == Change::RawChar ? RecordStats::RawChars : RecordStats::DrawnChars, line, uint64_t(n));
}

void FrameRecord::on_line(int line, const ngpc::K2GE &k)
{
	if (line < 0 || line >= ngpc::kScreenH)
		return;
	if (line == 0) {
		++m_frame;
		m_log.clear();
		snapshot(k);
		copy_state(m_lines[0], k);
		m_lines_done = 1;
		if (collect_stats) {
			++m_stats.frames;
			std::memset(m_frame_has, 0, sizeof m_frame_has);
		}
		return;
	}
	if (m_lines_done != line)  // the record started mid-frame: wait for line 0
		return;
	LineState &s = m_lines[size_t(line)];
	copy_state(s, k);
	m_lines_done = line + 1;

	if (collect_stats) {
		const LineState &p = m_lines[size_t(line - 1)];
		if (int d = count_diff(s.pal, p.pal, sizeof s.pal))
			count(RecordStats::Palette, line, uint64_t(d));
		if (int d = count_diff(s.regs + 0x32, p.regs + 0x32, 4))
			count(RecordStats::Scroll, line, uint64_t(d));
		if (int d = count_diff(s.regs + 0x02, p.regs + 0x02, 4) + (s.regs[0x12] != p.regs[0x12]))
			count(RecordStats::Window, line, uint64_t(d));
		int other = count_diff(s.regs, p.regs, sizeof s.regs) - count_diff(s.regs + 0x32, p.regs + 0x32, 4) -
		            count_diff(s.regs + 0x02, p.regs + 0x02, 4) - (s.regs[0x12] != p.regs[0x12]) -
		            (s.regs[0x08] != p.regs[0x08]) - (s.regs[0x09] != p.regs[0x09]) - (s.regs[0x10] != p.regs[0x10]);
		if (other)
			count(RecordStats::OtherRegs, line, uint64_t(other));
		if (int d = count_diff(s.spr, p.spr, sizeof s.spr) + count_diff(s.sprpal, p.sprpal, sizeof s.sprpal))
			count(RecordStats::Sprites, line, uint64_t(d));
		if (int d = count_diff(s.mono, p.mono, sizeof s.mono) + (s.mode != p.mode))
			count(RecordStats::MonoMode, line, uint64_t(d));
	}

	diff_chars(line, &k.vram[0x2000], m_cur.raw, Change::RawChar);
	diff_chars(line, drawn_chars(k), m_cur.drawn, Change::DrawnChar);
	if (std::memcmp(&k.vram[0x1000], m_cur.map.data(), 0x1000) != 0) {
		int n = 0;
		for (int e = 0; e < 2048; ++e) {
			const uint8_t *m = &k.vram[size_t(0x1000 + e * 2)];
			uint8_t *c = &m_cur.map[size_t(e) * 2];
			if (m[0] == c[0] && m[1] == c[1])
				continue;
			Change ch{ int16_t(line), Change::MapEntry, 0, uint16_t(e), {} };
			ch.data[0] = c[0] = m[0];
			ch.data[1] = c[1] = m[1];
			m_log.push_back(ch);
			++n;
		}
		count(RecordStats::Map, line, uint64_t(n));
	}
	const bool cells = k.render_hook && (k.render_hook->cell_chars[0] || k.render_hook->cell_chars[1]);
	if (cells || m_cur.cell_count) {
		int n = 0;
		for (int pc = 0; pc < 2048; ++pc) {
			const uint8_t *p = cell_ptr(k, pc);
			if (p == m_cell_ptr[size_t(pc)])
				continue;
			m_cell_ptr[size_t(pc)] = p;
			Change ch{ int16_t(line), Change::Cell, uint8_t(p != nullptr), uint16_t(pc), {} };
			if (p)
				std::memcpy(ch.data.data(), p, 16);
			apply(m_cur, ch);
			m_log.push_back(ch);
			++n;
		}
		if (n)
			count(RecordStats::Cells, line, uint64_t(n));
	}
}

void FrameRecord::record_static(const ngpc::K2GE &k)
{
	for (int y = 0; y < ngpc::kScreenH; ++y)
		on_line(y, k);
}

} // namespace cf2::hires
