// SPDX-License-Identifier: MIT
// A minimal hi-res compositor, standing in for the renderer core (src/hires/,
// renderer worker) so the text layer can be shown and checked before the core
// exists. Only cf2-hires-text-shot and the tests use it.
//
// It records each line's VRAM (registers, palettes, maps, characters) while
// `capture` is set, then composes the frame at scale N with the K2GE's own
// rules (src/ngpc/k2ge.cpp: back colour, sprites by priority, the two planes,
// the window, NEG), taking every tile as an indexed 8N x 8N tile from the
// TileSource if it has one, else nearest-neighbour from its 16 bytes. With no
// source the result is the native frame scaled by nearest-neighbour.
#pragma once

#include "ngpc/k2ge.h"
#include "text_layer.h"

#include <array>
#include <cstdint>
#include <vector>

namespace cf2::hires::text {

class StubRenderer : public ngpc::RenderHook {
public:
	StubRenderer() : m_lines(ngpc::kScreenH) {}
	bool capture = false;
	void before_line(int line, const ngpc::K2GE &k) override;

	struct Stats {
		uint64_t text_tiles = 0;   // distinct (tile, bytes) the source redrew
		uint64_t other_tiles = 0;  // distinct (tile, bytes) drawn nearest
	};
	// Composes the captured frame: out = 160N x 152N pixels of 0x00RRGGBB.
	void compose(int scale, const TileSource *src, std::vector<uint32_t> &out, Stats *stats = nullptr) const;
	// The captured VRAM of `line` (tests).
	std::array<uint8_t, 0x4000> &line_vram(int line) { return m_lines[size_t(line)]; }

private:
	std::vector<std::array<uint8_t, 0x4000>> m_lines;
};

// Nearest-neighbour upscale of a native frame (160 x 152) by N.
std::vector<uint32_t> nearest(const uint32_t *frame, int scale);

} // namespace cf2::hires::text
