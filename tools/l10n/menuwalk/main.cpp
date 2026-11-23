// SPDX-License-Identifier: MIT
// cf2-menu-walk: runs the recompiled game headless (as cf2-l10n-shot) and, the
// first time each menu comes up, takes the pad over and walks the cursor to
// every item the menu record's movement links reach, then back to the item it
// started on, and gives the pad back to the script (whose clock waits meanwhile).
// It checks that the game's cursor (RAM 0x416A) lands where the record says
// after every press, and writes a PNG at each item.
//
//   cf2-menu-walk --rom PATH --input SCRIPT --out DIR [--lang FILE.json] [--save PATH]
//                 [--frames N] [--pin] [--game LIST]
//
// A menu is up when the dialogue box waits for an answer (RAM 0x4150 bit 6): a
// menu record, a choice list or a yes/no prompt (their built-in records); the record is read as the cursor code reads it:
// first item (0x4174), item offsets (0x4178), count (0x4168). Each walked menu
// is one line of DIR/walk.txt: first item address, the text id when the address
// is a translated (overlay) menu, items, reached, mismatches.
#include "game/l10n.h"
#include "ngpc/image.h"
#include "ngpc/input_script.h"
#include "ngpc/machine.h"
#include "override.h"
#include "rt.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

extern const cf2rt::GenTable cf2_gen_table;
namespace fs = std::filesystem;

namespace {

constexpr uint32_t kFlags = 0x4150, kPromptUp = 0x40;
constexpr uint32_t kCount = 0x4168, kCursor = 0x416A, kItems = 0x4174, kOffsets = 0x4178;
constexpr int kPressFrames = 1, kGapFrames = 9;  // one press, then time for the cursor step and sound
constexpr uint8_t kDirBit[4] = { ngpc::PAD_UP, ngpc::PAD_DOWN, ngpc::PAD_LEFT, ngpc::PAD_RIGHT };
const char *const kDirName[4] = { "up", "down", "left", "right" };

struct Item {
	int x, y, link[4];
};

uint32_t peek32(const ngpc::Machine &m, uint32_t a)
{
	return uint32_t(m.peek(a)) | uint32_t(m.peek(a + 1)) << 8 | uint32_t(m.peek(a + 2)) << 16 |
	       uint32_t(m.peek(a + 3)) << 24;
}

std::vector<Item> read_menu(const ngpc::Machine &m, uint32_t first)
{
	std::vector<Item> items;
	const int n = m.peek(kCount);
	for (int i = 0; i < n; ++i) {
		const uint32_t rec = first + m.peek(kOffsets + uint32_t(i));
		Item it{ m.peek(rec), m.peek(rec + 1), { m.peek(rec + 2), m.peek(rec + 3), m.peek(rec + 4), m.peek(rec + 5) } };
		items.push_back(it);
	}
	return items;
}

// The shortest list of directions from item `from` to item `to`, by the links.
std::vector<int> path(const std::vector<Item> &items, int from, int to)
{
	const int n = int(items.size());
	std::vector<int> prev(size_t(n), -1), how(size_t(n), -1);
	std::deque<int> q{ from };
	prev[size_t(from)] = from;
	while (!q.empty()) {
		const int a = q.front();
		q.pop_front();
		if (a == to)
			break;
		for (int d = 0; d < 4; ++d) {
			const int b = items[size_t(a)].link[d];
			if (b >= 0 && b < n && prev[size_t(b)] < 0) {
				prev[size_t(b)] = a;
				how[size_t(b)] = d;
				q.push_back(b);
			}
		}
	}
	std::vector<int> dirs;
	if (prev[size_t(to)] < 0)
		return dirs;
	for (int c = to; c != from; c = prev[size_t(c)])
		dirs.insert(dirs.begin(), how[size_t(c)]);
	return dirs;
}

} // namespace

int main(int argc, char **argv)
{
	std::string rom_path, input_path, out_dir, lang_path = "ja", save_path, game = "all";
	long frames = -1;
	bool pin = false;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		if (a == "--rom" && i + 1 < argc) rom_path = argv[++i];
		else if (a == "--input" && i + 1 < argc) input_path = argv[++i];
		else if (a == "--out" && i + 1 < argc) out_dir = argv[++i];
		else if (a == "--lang" && i + 1 < argc) lang_path = argv[++i];
		else if (a == "--save" && i + 1 < argc) save_path = argv[++i];
		else if (a == "--frames" && i + 1 < argc) frames = std::atol(argv[++i]);
		else if (a == "--game" && i + 1 < argc) game = argv[++i];
		else if (a == "--pin") pin = true;
		else {
			std::fprintf(stderr, "usage: cf2-menu-walk --rom PATH --input SCRIPT --out DIR [--lang FILE.json] "
			                     "[--save PATH] [--frames N] [--pin] [--game LIST]\n");
			return 1;
		}
	}
	if (rom_path.empty() || input_path.empty() || out_dir.empty()) {
		std::fprintf(stderr, "--rom, --input and --out are required\n");
		return 1;
	}
	std::ifstream f(rom_path, std::ios::binary);
	std::vector<uint8_t> rom((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	std::string err;
	ngpc::InputScript script;
	if (rom.empty() || !script.load(input_path, &err)) {
		std::fprintf(stderr, "cannot read the ROM or the script %s\n", err.c_str());
		return 1;
	}
	if (frames < 0)
		frames = 20000;
	cf2::game::l10n::Language lang;
	const bool use_lang = lang_path != "ja";
	std::map<uint32_t, int> menu_id;  // overlay address of a translated menu's first item -> text id
	if (use_lang) {
		if (!lang.load(lang_path, rom, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
		for (const std::string &msg : lang.report().messages)
			if (msg.rfind("layout", 0) == 0)
				std::printf("  %s\n", msg.c_str());
		// text table 0x0E0000: find each menu string's translation, then its first item
		for (uint32_t id = 0; id < 6250; ++id) {
			const uint32_t off = 0x0E0000 + 4 * id;
			const uint32_t ptr = uint32_t(rom[off]) | uint32_t(rom[off + 1]) << 8 | uint32_t(rom[off + 2]) << 16 |
			                     uint32_t(rom[off + 3]) << 24;
			const uint32_t to = lang.remap(ptr);
			if (to == ptr || !cf2::game::l10n::Language::in_overlay(to))
				continue;
			const std::vector<uint8_t> &ov = lang.overlay();
			for (uint32_t p = to - cf2::game::l10n::kOverlayBase; p + 4 < ov.size() && ov[p];) {
				if (ov[p] == 0x0E) {
					menu_id[to + (p - (to - cf2::game::l10n::kOverlayBase)) + 5] = int(id);
					break;
				}
				p += (ov[p] >= 1 && ov[p] <= 8) ? 2 : 1;
			}
		}
	}
	ngpc::Options opt;
	if (pin)
		opt.pin_read_pcs = { 0x2006E3, 0x2006E7, 0x200712, 0x200716, 0x20293F, 0x202945 };
	ngpc::Machine m(opt);
	if (!m.load_rom(rom, &err) || (!save_path.empty() && !m.flash(0).load_dirty(save_path))) {
		std::fprintf(stderr, "cannot load the ROM or the save %s\n", err.c_str());
		return 1;
	}
	m.reset();
	cf2rt::Runtime rt(cf2_gen_table);
	if (!rt.attach(m.cpu(), &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	rt.record_fallback_pcs = false;
	if (use_lang) {
		m.flash(1).attach(cf2::game::l10n::chip_image(lang));
		cf2::game::l10n::set_active(&lang);
	}
	if (!cf2rt::use_game_code(rt, game, false, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	fs::create_directories(out_dir);
	FILE *log = std::fopen((fs::path(out_dir) / "walk.txt").string().c_str(), "w");
	std::set<uint32_t> walked;
	int up_frames = 0, menus = 0, bad_menus = 0;
	uint64_t sf = 0;
	for (long mf = 0; mf < frames && !m.shutdown_requested(); ++mf) {
		const bool up = (m.peek(kFlags) & kPromptUp) && m.peek(kCount) > 0;
		up_frames = up ? up_frames + 1 : 0;
		const uint32_t first = peek32(m, kItems) & 0xFFFFFF;
		if (up_frames >= 4 && !walked.count(first) && script.buttons_at(sf) == 0) {
			walked.insert(first);
			const std::vector<Item> items = read_menu(m, first);
			const int start = m.peek(kCursor);
			if (start >= int(items.size()))
				continue;
			std::vector<int> order;  // items in the order reached by breadth-first search
			std::vector<bool> seen(items.size(), false);
			std::deque<int> q{ start };
			seen[size_t(start)] = true;
			while (!q.empty()) {
				const int a = q.front();
				q.pop_front();
				order.push_back(a);
				for (int l : items[size_t(a)].link)
					if (l >= 0 && l < int(items.size()) && !seen[size_t(l)]) {
						seen[size_t(l)] = true;
						q.push_back(l);
					}
			}
			order.push_back(start);  // and back
			int at = start, mismatches = 0, presses = 0;
			std::set<int> reached{ start };
			const auto id = menu_id.find(first);
			char tag[48];
			if (id != menu_id.end())
				std::snprintf(tag, sizeof tag, "text.%d", id->second);
			else
				std::snprintf(tag, sizeof tag, "0x%06X", first);
			for (size_t k = 1; k < order.size(); ++k) {
				for (int d : path(items, at, order[k])) {
					const int want = items[size_t(at)].link[d];
					// a press the box did not take yet (it can still be setting the
					// menu up) leaves the cursor where it was: press again, up to 3 times
					for (int attempt = 0; attempt < 3 && (attempt == 0 || m.peek(kCursor) == at) && want != at; ++attempt)
					for (int i = 0; i < kPressFrames + kGapFrames; ++i, ++mf) {
						m.set_pad(i < kPressFrames ? kDirBit[d] : 0);
						m.run_frame();
						const int now = m.peek(kCursor);
						if (i == 3 && now != at && reached.insert(now).second) {
							char name[96];
							std::snprintf(name, sizeof name, "%s_item%d.png", tag, now);
							ngpc::write_png((fs::path(out_dir) / name).string(), m.framebuffer(), ngpc::kScreenW,
							                ngpc::kScreenH);
						}
					}
					++presses;
					const int got = m.peek(kCursor);
					if (got != want)
						++mismatches;
					std::fprintf(log, "  %s: item %d %s -> %d (record: %d)\n", tag, at, kDirName[d], got, want);
					at = got;
				}
			}
			const int live = int(std::count(seen.begin(), seen.end(), true));
			++menus;
			bad_menus += mismatches || at != start || int(reached.size()) != live;
			std::fprintf(log, "%s frame %ld script %llu: %zu items, %d reachable, %zu reached, %d presses, %d mismatches, back on %d (start %d)\n",
			             tag, mf, (unsigned long long)sf, items.size(), live, reached.size(), presses, mismatches, at, start);
			std::fflush(log);
			continue;
		}
		m.set_pad(script.buttons_at(sf++));
		m.run_frame();
	}
	std::fclose(log);
	std::printf("cf2-menu-walk: %d menus walked, %d with a problem (%s/walk.txt)\n", menus, bad_menus, out_dir.c_str());
	rt.detach();
	cf2::game::l10n::set_active(nullptr);
	return bad_menus ? 2 : 0;
}
