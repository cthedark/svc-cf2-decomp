// SPDX-License-Identifier: MIT
#include "l10n_layout.h"

#include <algorithm>

namespace cf2::game::l10n {

namespace {

// Kept in step with NO_BREAK_BEFORE / NO_BREAK_AFTER in tools/l10n/cf2text.py.
const char32_t kNoBreakBefore[] = U"、。，．・：；？！ー」』）〕］｝〉》】〙〗ゝゞヽヾ々…‥"
                                  U"ぁぃぅぇぉっゃゅょゎゕゖァィゥェォッャュョヮヵヶ"
                                  U")]},.!?:;";
const char32_t kNoBreakAfter[] = U"「『（〔［｛〈《【〘〖([{";

bool in(const char32_t *set, char32_t c)
{
	for (const char32_t *p = set; *p; ++p)
		if (*p == c)
			return true;
	return false;
}

int tiles_of(int px) { return (px + 7) / 8; }

int advance(const Piece &p, const font::Chain &f) { return f.glyph_or_fallback(p.cp).advance; }

// The pen after `p` is placed at pen `x` (pixels from the row start).
int place(const Piece &p, int x, const font::Chain &f)
{
	switch (p.kind) {
	case Piece::Char:
	case Piece::Space:
		return x + advance(p, f);
	case Piece::Zwsp:
		return x;
	case Piece::Tiles:
		return 8 * tiles_of(x) + 8 * p.tiles;
	case Piece::Col:
		return std::max(8 * tiles_of(x), 8 * p.tiles);
	}
	return x;
}

bool zero_width_mark(const Piece &p, const font::Chain &f)
{
	return p.kind == Piece::Char && advance(p, f) == 0;
}

} // namespace

bool is_cjk(char32_t c)
{
	return (c >= 0x2E80 && c <= 0x2FFF) || (c >= 0x3000 && c <= 0x30FF) || (c >= 0x3100 && c <= 0x312F) ||
	       (c >= 0x3190 && c <= 0x31FF) || (c >= 0x3400 && c <= 0x4DBF) || (c >= 0x4E00 && c <= 0x9FFF) ||
	       (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFF00 && c <= 0xFFEF) || (c >= 0x20000 && c <= 0x2FFFF);
}

bool no_break_before(char32_t c) { return in(kNoBreakBefore, c); }
bool no_break_after(char32_t c) { return in(kNoBreakAfter, c); }

bool break_between(const Piece &a, const Piece &b, const font::Chain &f)
{
	if (zero_width_mark(b, f))
		return false;  // never separate a combining mark from its base
	const bool ca = a.kind == Piece::Char && is_cjk(a.cp);
	const bool cb = b.kind == Piece::Char && is_cjk(b.cp);
	if (!ca && !cb)
		return false;
	if (b.kind == Piece::Char && no_break_before(b.cp))
		return false;
	if (a.kind == Piece::Char && no_break_after(a.cp))
		return false;
	return true;
}

Fit fit(const std::vector<Piece> &line, const font::Chain &f, int room, Mode mode, int start_tiles)
{
	Fit out;
	const size_t n = line.size();
	int x = 8 * start_tiles;
	bool content = start_tiles > 0;
	size_t row_begin = 0;
	size_t i = 0;
	auto word_end = [&](size_t from) {
		size_t k = from + 1;
		while (k < n) {
			const Piece &p = line[k];
			if (p.kind == Piece::Space || p.kind == Piece::Zwsp || p.kind == Piece::Col)
				break;
			if (break_between(line[k - 1], p, f))
				break;
			++k;
		}
		return k;
	};
	size_t last_end = 0;  // end of the last piece placed on the current row
	while (i < n) {
		// Spaces before the next word: kept if the word stays on this row.
		int sx = x;
		while (i < n && (line[i].kind == Piece::Space || line[i].kind == Piece::Zwsp)) {
			sx = place(line[i], sx, f);
			++i;
		}
		if (i == n)
			break;  // trailing spaces are dropped
		if (line[i].kind == Piece::Col) {  // spaces before {col} are dropped
			const int nx = place(line[i], x, f);
			if (mode == Mode::Clip && tiles_of(nx) > room) {
				out.clipped = true;
				out.rows.push_back({ row_begin, last_end, tiles_of(x) });
				return out;
			}
			x = nx;
			content = true;
			last_end = ++i;
			continue;
		}
		const size_t j = word_end(i);
		if (mode == Mode::Clip) {
			int cx = sx;
			for (size_t k = i; k < j; ++k) {
				const int nx = place(line[k], cx, f);
				if (tiles_of(nx) > room) {
					out.clipped = true;
					out.rows.push_back({ row_begin, k == i ? last_end : k, tiles_of(k == i ? x : cx) });
					return out;
				}
				cx = nx;
			}
			x = cx;
			content = true;
			last_end = i = j;
			continue;
		}
		int wx = sx;
		for (size_t k = i; k < j; ++k)
			wx = place(line[k], wx, f);
		if (tiles_of(wx) <= room) {
			x = wx;
			content = true;
			last_end = i = j;
			continue;
		}
		if (content) {  // the word goes to the next row; the spaces before it are dropped
			out.rows.push_back({ row_begin, last_end, tiles_of(x) });
			row_begin = i;
			x = 0;
			sx = 0;
			content = false;
			wx = 0;
			for (size_t k = i; k < j; ++k)
				wx = place(line[k], wx, f);
			if (tiles_of(wx) <= room) {
				x = wx;
				content = true;
				last_end = i = j;
				continue;
			}
		}
		// Wider than a whole row: break inside the word, before the piece that would overflow.
		x = sx;
		for (size_t k = i; k < j; ++k) {
			int nx = place(line[k], x, f);
			if (tiles_of(nx) > room && content && !zero_width_mark(line[k], f)) {
				out.rows.push_back({ row_begin, k, tiles_of(x) });
				row_begin = k;
				x = 0;
				nx = place(line[k], 0, f);
			}
			if (tiles_of(nx) > room)
				out.overlong = true;
			x = nx;
			content = true;
		}
		last_end = i = j;
	}
	out.rows.push_back({ row_begin, std::max(last_end, row_begin), tiles_of(x) });
	return out;
}

int measure(const std::vector<Piece> &line, const font::Chain &f)
{
	const Fit r = fit(line, f, 1 << 20, Mode::Clip);
	return r.rows.empty() ? 0 : r.rows.back().tiles;
}

} // namespace cf2::game::l10n
