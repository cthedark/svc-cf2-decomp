// SPDX-License-Identifier: MIT
// cf2-l10n-probe: records where and how the game draws text, for the
// translation export (tools/l10n/export.py reads its output).
//
//   cf2-l10n-probe --rom PATH --input SCRIPT [--frames N] [--save PATH] --out FILE.json
//
// Plays SCRIPT on the interpreter and, every time an instruction is about to
// run at the entry of one of the text routines below, notes the string address
// and the text area it is drawn into (capacity and row width in tiles, the
// window row width 0x415C and layout 0x4158), keyed by the caller (the return
// address on the stack). Same keys are counted, not repeated. Writes one JSON
// object: {"script":..., "frames":N, "draws":[...], "lookups":[...]}.
//
// Register conventions: docs/notes-game.md ("What each rewritten routine does").
#include "ngpc/input_script.h"
#include "ngpc/machine.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace {

enum Kind { DRAW_TEXT, DRAW_PLAIN, DRAW_NAME, CARD_NAME, CARD_ABILITY, LOOKUP, YES_NO_LABEL };

// The yes/no prompt's label loop (inside draw_text's prompt code, 0x206100-0x206196):
// XIZ = the label (0x206199 or 0x2061A7) on the first pass, XIX = the tile it is drawn
// from, L = tiles of the area used so far, QH = the area's capacity; the loop draws
// one glyph per pass (call 0x2459CC) while L < QH. Recorded on the first pass only.
constexpr uint32_t kYesNoLabels[2] = { 0x206199, 0x2061A7 };

struct Entry {
	uint32_t addr;
	const char *name;
	Kind kind;
};

const Entry kEntries[] = {
	{ 0x205FE2, "draw_text", DRAW_TEXT },     { 0x206425, "draw_plain", DRAW_PLAIN },
	{ 0x206589, "draw_name", DRAW_NAME },     { 0x206651, "draw_card_name", CARD_NAME },
	{ 0x206686, "draw_card_ability", CARD_ABILITY }, { 0x2067FF, "string_address", LOOKUP },
	{ 0x206178, "yes_no_label", YES_NO_LABEL },
};

// What one draw looked like. Same key = same caller, source and area.
using DrawKey = std::tuple<uint32_t /*routine*/, uint32_t /*caller*/, uint32_t /*src*/, uint16_t /*tile*/,
                           uint8_t /*cap*/, uint8_t /*row*/, uint8_t /*win width*/, uint8_t /*layout*/>;
struct Seen {
	uint64_t count = 0;
	uint64_t first_frame = 0;
};

struct Probe {
	ngpc::Machine *m = nullptr;
	uint64_t frame = 0;
	std::map<DrawKey, Seen> draws;
	std::map<std::tuple<uint16_t, uint32_t>, Seen> lookups;  // (text id, caller)

	uint32_t rd32(uint32_t a) const
	{
		return uint32_t(m->peek(a)) | uint32_t(m->peek(a + 1)) << 8 | uint32_t(m->peek(a + 2)) << 16 |
		       uint32_t(m->peek(a + 3)) << 24;
	}

	void on_insn()
	{
		ngpc::Cpu &c = m->cpu();
		const uint32_t pc = c.insn_pc();
		const Entry *e = nullptr;
		for (const Entry &x : kEntries)
			if (x.addr == pc)
				e = &x;
		if (!e)
			return;
		const int bank = (c.sr() >> 8) & 3;
		const uint32_t xwa = c.xwa(bank), xbc = c.xbc(bank), xde = c.xde(bank), xhl = c.xhl(bank);
		const uint32_t caller = rd32(c.xsp()) & 0xFFFFFF;
		const uint8_t win_width = m->peek(0x415C), layout = m->peek(0x4158);
		auto note = [&](Seen &s) {
			if (s.count++ == 0)
				s.first_frame = frame;
		};
		switch (e->kind) {
		case LOOKUP:
			note(lookups[{ uint16_t(xwa), caller }]);
			return;
		case DRAW_TEXT:
		case DRAW_PLAIN:
			note(draws[{ pc, caller, xde & 0xFFFFFF, uint16_t(xbc & 0x1FF), uint8_t(xhl >> 8), uint8_t(xhl),
			             win_width, layout }]);
			return;
		case DRAW_NAME:  // on the renderer's registers: QH = capacity, QL = row width
			note(draws[{ pc, caller, c.xiz() & 0xFFFFFF, uint16_t(((c.xix() & 0xFFFF) - 0xA000) / 16),
			             uint8_t(xhl >> 24), uint8_t(xhl >> 16), win_width, layout }]);
			return;
		case CARD_NAME:
		case CARD_ABILITY:  // WA = card number, BC = first tile, H = room
			note(draws[{ pc, caller, xwa & 0xFFFF, uint16_t(xbc & 0x1FF), uint8_t(xhl >> 8), 0, win_width,
			             layout }]);
			return;
		case YES_NO_LABEL: {  // capacity = the tiles left for the label (QH - L), row = the window row
			const uint32_t label = c.xiz() & 0xFFFFFF;
			if (label != kYesNoLabels[0] && label != kYesNoLabels[1])
				return;  // a later pass of the loop
			const uint8_t cap = uint8_t(xhl >> 24), used = uint8_t(xhl);
			// the stack top is the pushed XIZ (0x206137), not a return address: the caller is the loop
			note(draws[{ pc, pc, label, uint16_t(((c.xix() & 0xFFFF) - 0xA000) / 16),
			             uint8_t(cap > used ? cap - used : 0), win_width, win_width, layout }]);
			return;
		}
		}
	}
};

void usage()
{
	std::fprintf(stderr,
	             "usage: cf2-l10n-probe --rom PATH --input SCRIPT [--frames N] [--save PATH] --out FILE.json\n");
}

} // namespace

int main(int argc, char **argv)
{
	std::string rom_path, input_path, save_path, out_path;
	long frames = -1;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--rom" && i + 1 < argc) rom_path = argv[++i];
		else if (a == "--input" && i + 1 < argc) input_path = argv[++i];
		else if (a == "--save" && i + 1 < argc) save_path = argv[++i];
		else if (a == "--out" && i + 1 < argc) out_path = argv[++i];
		else if (a == "--frames" && i + 1 < argc) frames = std::atol(argv[++i]);
		else {
			usage();
			return 1;
		}
	}
	if (rom_path.empty() || input_path.empty() || out_path.empty()) {
		usage();
		return 1;
	}
	std::ifstream f(rom_path, std::ios::binary);
	if (!f) {
		std::fprintf(stderr, "cannot open %s\n", rom_path.c_str());
		return 1;
	}
	std::vector<uint8_t> rom((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	std::string err;
	ngpc::InputScript script;
	if (!script.load(input_path, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	if (frames < 0) {  // the script's "# end: frame N" line plus a little
		std::ifstream in(input_path);
		std::string line;
		frames = 1200;
		while (std::getline(in, line)) {
			unsigned long n = 0;
			if (std::sscanf(line.c_str(), "# end: frame %lu", &n) == 1)
				frames = long(n) + 60;
		}
	}
	ngpc::Machine m;
	if (!m.load_rom(rom, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	if (!save_path.empty() && !m.flash(0).load_dirty(save_path)) {
		std::fprintf(stderr, "cannot read save %s\n", save_path.c_str());
		return 1;
	}
	m.reset();
	Probe p;
	p.m = &m;
	m.cpu().trace_ctx = &p;
	m.cpu().trace_hook = [](void *ctx) { static_cast<Probe *>(ctx)->on_insn(); };
	for (long fr = 0; fr < frames && !m.shutdown_requested(); ++fr) {
		p.frame = uint64_t(fr);
		m.set_pad(script.buttons_at(uint64_t(fr)));
		m.run_frame();
	}

	FILE *out = std::fopen(out_path.c_str(), "w");
	if (!out) {
		std::fprintf(stderr, "cannot write %s\n", out_path.c_str());
		return 1;
	}
	std::fprintf(out, "{\"script\": \"%s\", \"frames\": %ld,\n \"draws\": [", input_path.c_str(), frames);
	bool first = true;
	for (const auto &[k, s] : p.draws) {
		const auto &[routine, caller, src, tile, cap, row, win, layout] = k;
		const char *name = "";
		for (const Entry &x : kEntries)
			if (x.addr == routine)
				name = x.name;
		std::fprintf(out,
		             "%s\n  {\"routine\": \"%s\", \"caller\": \"0x%06X\", \"src\": \"0x%06X\", \"tile\": %u, "
		             "\"capacity\": %u, \"row\": %u, \"window_width\": %u, \"layout\": %u, \"count\": %llu, "
		             "\"first_frame\": %llu}",
		             first ? "" : ",", name, caller, src, tile, cap, row, win, layout, (unsigned long long)s.count,
		             (unsigned long long)s.first_frame);
		first = false;
	}
	std::fprintf(out, "],\n \"lookups\": [");
	first = true;
	for (const auto &[k, s] : p.lookups) {
		const auto &[id, caller] = k;
		std::fprintf(out, "%s\n  {\"id\": %u, \"caller\": \"0x%06X\", \"count\": %llu, \"first_frame\": %llu}",
		             first ? "" : ",", id, caller, (unsigned long long)s.count, (unsigned long long)s.first_frame);
		first = false;
	}
	std::fprintf(out, "]}\n");
	std::fclose(out);
	std::printf("cf2-l10n-probe: %ld frames, %zu distinct draws, %zu distinct lookups -> %s\n", frames,
	            p.draws.size(), p.lookups.size(), out_path.c_str());
	return 0;
}
