// SPDX-License-Identifier: MIT
#include "text_records.h"

#include <algorithm>

namespace cf2::hires::text {

std::shared_ptr<Run> Records::begin_run(uint8_t paper, uint8_t ink)
{
	auto r = std::make_shared<Run>();
	r->serial = ++m_serial;
	r->paper = uint8_t(paper & 3);
	r->ink = uint8_t(ink & 3);
	m_frame.push_back(r);
	return r;
}

void Records::cell(const std::shared_ptr<Run> &run, uint16_t tile, const TileBytes &bytes)
{
	Entry &e = m_tiles[tile & 0x1FF];
	m_prev[tile & 0x1FF] = e;
	e.run = run;
	e.cell = int(run->tiles.size());
	e.bytes = bytes;
	run->tiles.push_back(uint16_t(tile & 0x1FF));
}

void Records::forget(uint16_t tile)
{
	Entry &e = m_tiles[tile & 0x1FF];
	if (!e.run)
		return;
	m_prev[tile & 0x1FF] = e;
	e.run.reset();
}

bool Records::find(uint16_t tile, const uint8_t *bytes, Hit &out) const
{
	for (const Entry *e : { &m_tiles[tile & 0x1FF], &m_prev[tile & 0x1FF] })
		if (e->run && std::equal(e->bytes.begin(), e->bytes.end(), bytes)) {
			out.run = e->run.get();
			out.cell = e->cell;
			return true;
		}
	return false;
}

void Records::clear()
{
	for (Entry &e : m_tiles)
		e = Entry();
	for (Entry &e : m_prev)
		e = Entry();
	m_frame.clear();
	m_serial = 0;
}

Records &records()
{
	static Records r;
	return r;
}

TileBytes recoloured(const TileBytes &t, uint8_t paper, uint8_t ink)
{
	paper &= 3;
	ink &= 3;
	if (paper == 1 && ink == 3)
		return t;
	TileBytes out{};
	for (int row = 0; row < 8; ++row) {
		const uint16_t bits = uint16_t(t[size_t(2 * row)] | t[size_t(2 * row + 1)] << 8);
		uint16_t o = 0;
		for (int px = 0; px < 8; ++px) {
			const int shift = 14 - 2 * px;
			const bool is_ink = ((bits >> shift) & 2) != 0;
			o = uint16_t(o | (is_ink ? ink : paper) << shift);
		}
		out[size_t(2 * row)] = uint8_t(o);
		out[size_t(2 * row + 1)] = uint8_t(o >> 8);
	}
	return out;
}

} // namespace cf2::hires::text
