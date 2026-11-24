// SPDX-License-Identifier: MIT
// Per-line record of the K2GE state for the high-resolution renderer
// (docs/upscale.md, "Render model as built").
//
// The K2GE draws line by line, and the game changes its state between lines
// (HBlank micro-DMA palette gradients, scroll splits). The record is installed as
// the K2GE's LineTap and, for each visible line, copies everything the line's
// pixels depend on except character and map RAM (LineState, ~1 KB). Character
// RAM (as written and as drawn after override-pack substitution), map RAM and the
// position-keyed override tiles are kept as a snapshot at line 0 plus a change
// log: at each later line the record compares them with its working copy and logs
// every changed tile slot, map entry or override cell with the line it first shows
// on. Comparing (rather than hooking K2GE::write) also sees writes that bypass it
// (HLE SYSFONTSET) and override-pack shadow changes.
//
// Rendering only: the record reads the K2GE and never changes it.
#pragma once

#include "ngpc/k2ge.h"

#include <array>
#include <cstdint>
#include <vector>

namespace cf2::hires {

struct LineState {
	uint8_t regs[0x40];    // 0x000-0x03F: window, scroll, priority, sprite offset, 0x012
	uint8_t mono[0x20];    // 0x100-0x11F: K1GE mono palettes, back colour control 0x118
	uint8_t pal[0x200];    // 0x200-0x3FF: palette RAM
	uint8_t spr[0x100];    // 0x800-0x8FF: sprite table
	uint8_t sprpal[0x40];  // 0xC00-0xC3F: sprite palette codes
	uint8_t mode;          // 0x7E2

	uint16_t color(int off) const  // palette word at K2GE offset 0x200-0x3FF
	{
		return uint16_t((pal[off - 0x200] | pal[off - 0x200 + 1] << 8) & 0x0fff);
	}
	bool compat() const { return mode & 0x80; }
	uint16_t mono_color(int group, int index) const
	{
		const int shade = mono[group * 4 + index] & 7;
		return color(0x380 + group * 16 + shade * 2);
	}
};

// Character/map state at one line.
struct VramView {
	std::array<uint8_t, 0x2000> raw{};    // character RAM (VRAM 0xA000) as the CPU wrote it
	std::array<uint8_t, 0x2000> drawn{};  // as the K2GE draws it (an override pack's shadow)
	std::array<uint8_t, 0x1000> map{};    // VRAM 0x9000-0x9FFF: plane 1 then plane 2
	// Position-keyed override per plane cell (plane * 1024 + cell): the tile drawn
	// there instead of its slot's, when has_cell.
	std::array<std::array<uint8_t, 16>, 2048> cell{};
	std::array<uint8_t, 2048> has_cell{};
	int cell_count = 0;
};

struct Change {
	enum Kind : uint8_t { RawChar, DrawnChar, MapEntry, Cell };
	int16_t line;    // first line it shows on (1-151)
	Kind kind;
	uint8_t present; // Cell: 1 = override set, 0 = removed
	uint16_t index;  // slot 0-511, map entry 0-2047, or plane cell 0-2047
	std::array<uint8_t, 16> data;  // 16 bytes (RawChar/DrawnChar/Cell) or 2 (MapEntry)
};

// Applies a change to a view.
void apply(VramView &v, const Change &c);

// How often the state changes between lines of a frame (docs/upscale.md,
// "Render model measurements"). A category counts on line L (1-151) when L's
// value differs from line L-1's.
struct RecordStats {
	enum Cat { Palette, Scroll, Window, OtherRegs, Sprites, MonoMode, RawChars, DrawnChars, Map, Cells, kCats };
	static const char *name(int cat);
	uint64_t frames = 0;
	uint64_t lines[kCats] = {};        // lines with a change
	uint64_t frames_with[kCats] = {};  // frames with at least one such line
	uint64_t units[kCats] = {};        // bytes (registers/palette/sprites) or slots/entries/cells changed
	long first_frame[kCats], first_line[kCats];
	RecordStats()
	{
		for (int i = 0; i < kCats; ++i)
			first_frame[i] = first_line[i] = -1;
	}
};

class FrameRecord final : public ngpc::LineTap {
public:
	void on_line(int line, const ngpc::K2GE &k2ge) override;

	// True once lines 0-151 were recorded since the last line 0.
	bool complete() const { return m_lines_done == ngpc::kScreenH; }
	const LineState &line(int y) const { return m_lines[size_t(y)]; }
	const VramView &start() const { return m_start; }          // state at line 0
	const std::vector<Change> &changes() const { return m_log; }  // ordered by line
	long frame() const { return m_frame; }  // frames started since construction - 1

	bool collect_stats = false;
	const RecordStats &stats() const { return m_stats; }

	// Records a frame from a K2GE without running a machine (tests, tools):
	// calls on_line(0..151) with the same state.
	void record_static(const ngpc::K2GE &k2ge);

private:
	std::array<LineState, ngpc::kScreenH> m_lines{};
	VramView m_start, m_cur;
	std::array<const uint8_t *, 2048> m_cell_ptr{};
	std::vector<Change> m_log;
	int m_lines_done = 0;
	long m_frame = -1;
	RecordStats m_stats;
	bool m_frame_has[RecordStats::kCats] = {};

	void snapshot(const ngpc::K2GE &k2ge);
	void diff_chars(int line, const uint8_t *src, std::array<uint8_t, 0x2000> &cur, Change::Kind kind);
	void count(int cat, int line, uint64_t units);
};

} // namespace cf2::hires
