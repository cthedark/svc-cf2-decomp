// SPDX-License-Identifier: MIT
// Built-in tile filters (docs/upscale.md): upscale an 8x8 tile of colour indices
// on the fly when there is no hi-res art for it.
//
//   nearest  each pixel becomes an N x N block (the exactness reference)
//   epx      EPX / Scale2x and Scale3x (AdvMAME2x/3x) rules, cascaded for N = 4,
//            6, 8; N = 5 and 7 take the 6x / 8x cascade with each source pixel's two
//            middle sub-pixels joined (E if either is E, else the smaller index), so
//            the result stays mirror/transpose-symmetric.
//            Written from the published rule descriptions (Eric Johnston's EPX,
//            Andrea Mazzoleni's Scale2x/3x pages); no code from any implementation.
//
// The filters work on indices with a ring of neighbour pixels around the tile
// (kRing wide, from the neighbouring map cells or adjacent sprites), so edges
// between tiles of one picture are smoothed like the inside. Ring values: 0 =
// transparent, 1-3 = that index in the same palette, 4-7 = index - 4 in another
// palette (never equal to a centre colour). An output pixel that would take a
// 4-7 value keeps the source pixel's index instead.
#pragma once

#include "art.h"

#include <string>

namespace cf2::hires {

enum class Filter { Nearest, Epx };
bool parse_filter(const std::string &s, Filter *f);
const char *filter_name(Filter f);

constexpr int kRing = 2;
constexpr int kGrid = 8 + 2 * kRing;  // grid side: tile + ring

// grid: kGrid x kGrid values 0-7, the tile at (kRing, kRing). Fills out (8n)^2.
void filter_tile(Filter f, const uint8_t *grid, int n, HiTile &out);

} // namespace cf2::hires
