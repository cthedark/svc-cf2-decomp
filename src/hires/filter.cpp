// SPDX-License-Identifier: MIT
#include "filter.h"

#include <algorithm>
#include <vector>

namespace cf2::hires {

bool parse_filter(const std::string &s, Filter *f)
{
	if (s == "nearest") { *f = Filter::Nearest; return true; }
	if (s == "epx" || s == "scale2x" || s == "scalex") { *f = Filter::Epx; return true; }
	return false;
}

const char *filter_name(Filter f)
{
	return f == Filter::Nearest ? "nearest" : "epx";
}

namespace {

struct Grid {
	int w = 0;
	std::vector<uint8_t> v;
	uint8_t at(int x, int y) const
	{
		x = x < 0 ? 0 : x >= w ? w - 1 : x;
		y = y < 0 ? 0 : y >= w ? w - 1 : y;
		return v[size_t(y * w + x)];
	}
};

// Scale2x / EPX: E's four sub-pixels from its orthogonal neighbours B (up),
// D (left), F (right), H (down).
Grid scale2(const Grid &g)
{
	Grid o;
	o.w = g.w * 2;
	o.v.resize(size_t(o.w) * size_t(o.w));
	for (int y = 0; y < g.w; ++y)
		for (int x = 0; x < g.w; ++x) {
			const uint8_t B = g.at(x, y - 1), D = g.at(x - 1, y), E = g.at(x, y), F = g.at(x + 1, y),
			              H = g.at(x, y + 1);
			uint8_t e0 = E, e1 = E, e2 = E, e3 = E;
			if (B != H && D != F) {
				if (D == B) e0 = D;
				if (B == F) e1 = F;
				if (D == H) e2 = D;
				if (H == F) e3 = F;
			}
			uint8_t *r0 = &o.v[size_t((2 * y) * o.w + 2 * x)];
			uint8_t *r1 = r0 + o.w;
			r0[0] = e0; r0[1] = e1; r1[0] = e2; r1[1] = e3;
		}
	return o;
}

// Scale3x: the 3x3 rule set over A B C / D E F / G H I.
Grid scale3(const Grid &g)
{
	Grid o;
	o.w = g.w * 3;
	o.v.resize(size_t(o.w) * size_t(o.w));
	for (int y = 0; y < g.w; ++y)
		for (int x = 0; x < g.w; ++x) {
			const uint8_t A = g.at(x - 1, y - 1), B = g.at(x, y - 1), C = g.at(x + 1, y - 1);
			const uint8_t D = g.at(x - 1, y), E = g.at(x, y), F = g.at(x + 1, y);
			const uint8_t G = g.at(x - 1, y + 1), H = g.at(x, y + 1), I = g.at(x + 1, y + 1);
			uint8_t e[9] = { E, E, E, E, E, E, E, E, E };
			if (B != H && D != F) {
				e[0] = D == B ? D : E;
				e[1] = (D == B && E != C) || (B == F && E != A) ? B : E;
				e[2] = B == F ? F : E;
				e[3] = (D == B && E != G) || (D == H && E != A) ? D : E;
				e[5] = (B == F && E != I) || (H == F && E != C) ? F : E;
				e[6] = D == H ? D : E;
				e[7] = (D == H && E != I) || (H == F && E != G) ? H : E;
				e[8] = H == F ? F : E;
			}
			for (int j = 0; j < 3; ++j)
				for (int i = 0; i < 3; ++i)
					o.v[size_t((3 * y + j) * o.w + 3 * x + i)] = e[j * 3 + i];
		}
	return o;
}

} // namespace

void filter_tile(Filter f, const uint8_t *grid, int n, HiTile &out)
{
	const int ts = 8 * n;
	out.size = ts;
	out.idx.assign(size_t(ts) * size_t(ts), 0);
	out.detail.clear();
	auto src = [&](int x, int y) { return grid[(y + kRing) * kGrid + x + kRing]; };
	if (f == Filter::Nearest || n == 1) {
		for (int y = 0; y < ts; ++y)
			for (int x = 0; x < ts; ++x)
				out.idx[size_t(y * ts + x)] = src(x / n, y / n);
		return;
	}
	// Cascade to M >= n: 2, 3, 4 = 2*2, 6 = 3*2, 8 = 2*2*2 (5 -> 6, 7 -> 8).
	static const int steps[9][3] = { {}, {}, { 2 }, { 3 }, { 2, 2 }, { 3, 2 }, { 3, 2 }, { 2, 2, 2 }, { 2, 2, 2 } };
	Grid g;
	g.w = kGrid;
	g.v.assign(grid, grid + kGrid * kGrid);
	int m = 1;
	for (int s : steps[n]) {
		if (!s)
			break;
		g = s == 2 ? scale2(g) : scale3(g);
		m *= s;
	}
	const int off = kRing * m;
	if (m == n + 1) {
		// N = 5, 7: the 6x / 8x cascade, each source pixel's n + 1 sub-pixels merged
		// into n by joining its two middle ones (output k < mid: sub-pixel k; mid: k
		// and k + 1; > mid: k + 1). A joined pair (or 2 x 2 block) keeps E, the
		// source pixel's own index, if any of them has it, else the smallest index:
		// both are the same under mirroring and transposition, so the result is as
		// symmetric as the rules (taking either middle sub-pixel was not), and the
		// edge sub-pixels, where the rules round corners, all survive.
		const int mid = (n - 1) / 2;
		auto subs = [&](int k, int *s) {  // sub-pixels of output k of a source pixel
			const int base = (k / n) * m, j = k % n;
			s[0] = base + (j <= mid ? j : j + 1);
			s[1] = j == mid ? s[0] + 1 : s[0];
		};
		for (int y = 0; y < ts; ++y) {
			int sy[2];
			subs(y, sy);
			for (int x = 0; x < ts; ++x) {
				int sx[2];
				subs(x, sx);
				const uint8_t E = src(x / n, y / n);
				uint8_t best = 0xff;
				bool has_e = false;
				for (int a = 0; a < 2; ++a)
					for (int b = 0; b < 2; ++b) {
						uint8_t v = g.v[size_t((sy[a] + off) * g.w + sx[b] + off)];
						if (v > 3)
							v = E;
						has_e |= v == E;
						best = std::min(best, v);
					}
				out.idx[size_t(y * ts + x)] = has_e ? E : best;
			}
		}
		return;
	}
	for (int y = 0; y < ts; ++y)
		for (int x = 0; x < ts; ++x) {
			const int gx = x * m / n, gy = y * m / n;  // M = n here
			uint8_t v = g.v[size_t((gy + off) * g.w + gx + off)];
			if (v > 3)
				v = src(x / n, y / n);
			out.idx[size_t(y * ts + x)] = v;
		}
}

} // namespace cf2::hires
