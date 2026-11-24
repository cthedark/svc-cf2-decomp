// SPDX-License-Identifier: MIT
// cf2-l10n-leftover: finds Japanese still on screen during a run with a language
// pack, without OCR (phase 6a done test, docs/done-test.md).
//
//   cf2-l10n-leftover --rom PATH --keys FILE --out DIR [--input SCRIPT] [--lang FILE.json]
//                     [--gfx PACK]... [--save PATH] [--frames N] [--pin] [--game LIST]
//                     [--every N] [--max-png N] [--bot SPEC] [--bot-log PATH] [--record PATH]
//
// --keys FILE (tools/l10n/leftover_keys.py) lists the tile keys (FNV-1a 64 of the 16
// bytes, as override packs key tiles) that are Japanese:
//   g KEY GLYPH   a ROM font glyph of a kana/kanji character (0x08D00C + 16 * GLYPH),
//                 in every colour form the text renderer can give it
//   p KEY ITEM    a tile of a Japanese or mixed picture item (tools/gfx/text_graphics.json)
// Every N-th frame (default 1) the tool takes the character tiles as the K2GE draws
// them, i.e. after the override pack (the render hook's shadow, not raw VRAM), finds
// the slots whose tile is a Japanese key, and renders the frame twice: as it is, and
// with those slots blanked. A map cell or sprite of such a slot counts as visible
// only where the two pictures differ, so the window, scroll, priorities and covering
// layers are taken into account by the renderer itself.
// Output in DIR: leftover.json (segments of frames with the same hits: first, last,
// frames, hits {kind, glyph or item, layer, x, y}; and the sources the text renderer
// drew in the ROM's glyphs, with the first frame), and up to --max-png sample PNGs
// (left the frame, right the same with the hit cells outlined: red = text glyph,
// yellow = picture tile).
//
// --bot SPEC plays with a src/bot input provider, as ngpc-run --bot does, on the
// recompiled game. The bot names texts by their ROM address (src/bot/rom_data.cpp);
// with a pack the game's text pointers (RAM 0x4110, 0x4174) point into the overlay,
// so the bot is shown the ROM address of the same string (see BotView below).
#include "../../../src/bot/bot.h"
#include "game/l10n.h"
#include "gfx/override.h"
#include "gfx/pack.h"
#include "ngpc/image.h"
#include "ngpc/input_script.h"
#include "ngpc/machine.h"
#include "override.h"
#include "rt.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

extern const cf2rt::GenTable cf2_gen_table;
namespace fs = std::filesystem;

namespace {

uint64_t fnv(const uint8_t *b)
{
	uint64_t h = 0xCBF29CE484222325ull;
	for (int i = 0; i < 16; ++i) {
		h ^= b[i];
		h *= 0x100000001B3ull;
	}
	return h;
}

// What a Japanese key is: a glyph number (kind 'g') or a picture item index (kind 'p').
struct KeyInfo {
	char kind;
	int id;
	// Position-keyed picture key ("q" lines): counts only in these plane cells
	// (plane 0/1 << 10 | VRAM map cell); empty = anywhere.
	std::vector<int> cells;
};

// Chains to the override pack's hook and can force a character image for the
// tool's own second render.
struct ViewHook final : ngpc::RenderHook {
	cf2::gfx::TileOverrides *inner = nullptr;
	const uint8_t *forced = nullptr;
	void before_line(int line, const ngpc::K2GE &k) override
	{
		if (inner) {
			inner->before_line(line, k);
			chars = inner->chars;
			cell_chars[0] = inner->cell_chars[0];
			cell_chars[1] = inner->cell_chars[1];
		}
		if (forced)
			chars = forced;
		else if (!inner)
			chars = nullptr;
	}
};

struct Cell {
	char layer;  // '1', '2', 's'
	int x, y, slot;
	int cell = -1;  // planes: plane 0/1 << 10 | VRAM map cell; sprites -1
};

std::vector<Cell> visible_cells(const ngpc::K2GE &k)
{
	const auto &v = k.vram;
	std::vector<Cell> out;
	const struct { char l; int base, sxo; } planes[2] = { { '1', 0x1000, 0x32 }, { '2', 0x1800, 0x34 } };
	for (const auto &p : planes) {
		const int sx = v[size_t(p.sxo)], sy = v[size_t(p.sxo + 1)];
		for (int ty = 0; ty < 32; ++ty)
			for (int tx = 0; tx < 32; ++tx) {
				int x = (tx * 8 - sx) & 255, y = (ty * 8 - sy) & 255;
				if (x > 248) x -= 256;
				if (y > 248) y -= 256;
				if (x >= 160 || y >= 152 || x <= -8 || y <= -8)
					continue;
				const int a = p.base + 2 * (32 * ty + tx);
				out.push_back({ p.l, x, y, (v[size_t(a)] | v[size_t(a + 1)] << 8) & 0x1FF,
				                (p.l == '1' ? 0 : 1) << 10 | (32 * ty + tx) });
			}
	}
	int cx = 0, cy = 0;
	for (int i = 0; i < 64; ++i) {
		const int a = 0x800 + 4 * i;
		const int d = v[size_t(a)] | v[size_t(a + 1)] << 8;
		const int ox = v[size_t(a + 2)], oy = v[size_t(a + 3)];
		cx = (d & 0x400) ? (cx + ox) & 255 : (v[0x20] + ox) & 255;
		cy = (d & 0x200) ? (cy + oy) & 255 : (v[0x21] + oy) & 255;
		if (((d >> 11) & 3) == 0)
			continue;
		int x = cx, y = cy;
		if (x > 248) x -= 256;
		if (y > 248) y -= 256;
		if (x >= 160 || y >= 152)
			continue;
		out.push_back({ 's', x, y, d & 0x1FF, -1 });
	}
	return out;
}

void render(const ngpc::K2GE &k, std::vector<uint16_t> &px)
{
	px.resize(size_t(ngpc::kScreenW) * ngpc::kScreenH);
	for (int line = 0; line < ngpc::kScreenH; ++line)
		k.render_line(line, &px[size_t(line) * ngpc::kScreenW]);
}

// --- the bot's view of a run with a pack ------------------------------------
// Overlay string -> the ROM string it translates, for the two text pointers the
// bot reads (src/bot/game_view.h kTextPtr 0x4110, kMenuRecord 0x4174).
struct Span {
	uint32_t ov, ov_end, rom, rom_len;
};
struct BotView {
	std::vector<Span> spans;  // sorted by ov
	const ngpc::Machine *m = nullptr;

	void build(const cf2::game::l10n::Language &lang, const std::vector<uint8_t> &rom)
	{
		constexpr uint32_t kTable = 0x0E0000;  // ROM offset of the text table (CPU 0x2E0000), 6250 ids
		std::vector<uint32_t> starts;
		for (uint32_t id = 0; id < 6250; ++id) {
			const uint32_t o = kTable + 4 * id;
			const uint32_t p = rom[o] | rom[o + 1] << 8 | rom[o + 2] << 16 | uint32_t(rom[o + 3]) << 24;
			if (p != 0xFFFFFFFF)
				starts.push_back(p & 0xFFFFFF);
		}
		std::sort(starts.begin(), starts.end());
		starts.erase(std::unique(starts.begin(), starts.end()), starts.end());
		for (size_t i = 0; i < starts.size(); ++i) {
			const uint32_t a = starts[i];
			const uint32_t o = lang.remap(a) & 0xFFFFFF;
			if (o == a)
				continue;
			const uint32_t len = i + 1 < starts.size() ? starts[i + 1] - a : 1;
			spans.push_back({ o, 0, a, len });
		}
		std::sort(spans.begin(), spans.end(), [](const Span &x, const Span &y) { return x.ov < y.ov; });
		for (size_t i = 0; i < spans.size(); ++i)
			spans[i].ov_end = i + 1 < spans.size() ? spans[i + 1].ov : spans[i].ov + 0x400;
	}
	const Span *find(uint32_t p) const
	{
		auto it = std::upper_bound(spans.begin(), spans.end(), p, [](uint32_t v, const Span &s) { return v < s.ov; });
		if (it == spans.begin())
			return nullptr;
		--it;
		return p < it->ov_end ? &*it : nullptr;
	}
	// Offset of the first menu code (0E) in a string, walking it as the game's
	// byte encoding (01-07 xx and 08 xx are pairs), or -1.
	int menu_at(uint32_t a, uint32_t limit) const
	{
		for (uint32_t i = 0; i < limit;) {
			const uint8_t b = m->peek(a + i);
			if (b == 0x0E)
				return int(i);
			if (b == 0)
				return -1;
			i += (b >= 1 && b <= 8) ? 2 : 1;
		}
		return -1;
	}
	uint32_t rom_pointer(uint32_t p, bool menu) const
	{
		const uint32_t q = p & 0xFFFFFF;
		const Span *s = cf2::game::l10n::Language::in_overlay(q) ? find(q) : nullptr;
		if (!s)
			return p;
		const uint32_t off = q - s->ov;
		if (menu) {
			const int zo = menu_at(s->ov, s->ov_end - s->ov), zr = menu_at(s->rom, s->rom_len);
			if (zo >= 0 && zr >= 0 && int(off) >= zo)
				return s->rom + uint32_t(zr) + (off - uint32_t(zo));
		}
		if (off == 0)
			return s->rom;
		const uint32_t span = std::max<uint32_t>(1, s->ov_end - s->ov), room = std::max<uint32_t>(1, s->rom_len - 1);
		return s->rom + 1 + std::min<uint32_t>(room - 1, uint32_t(uint64_t(off) * room / span));
	}
	uint8_t peek(uint32_t a) const
	{
		for (uint32_t base : { 0x4110u, 0x4174u })
			if (a >= base && a < base + 4) {
				const uint32_t p = uint32_t(m->peek(base)) | uint32_t(m->peek(base + 1)) << 8 |
				                   uint32_t(m->peek(base + 2)) << 16 | uint32_t(m->peek(base + 3)) << 24;
				return uint8_t(rom_pointer(p, base == 0x4174) >> (8 * (a - base)));
			}
		return m->peek(a);
	}
};

std::set<long> parse_frames(const char *s)
{
	std::set<long> out;
	std::stringstream ss(s);
	std::string item;
	while (std::getline(ss, item, ','))
		if (!item.empty())
			out.insert(std::atol(item.c_str()));
	return out;
}

const char *kUsage =
	"usage: cf2-l10n-leftover --rom PATH --keys FILE --out DIR [--input SCRIPT] [--lang FILE.json] [--gfx PACK]...\n"
	"       [--save PATH] [--frames N] [--pin] [--game LIST] [--every N] [--max-png N] [--png-at F,...]\n"
	"       [--bot SPEC] [--bot-log PATH] [--record PATH]\n";

} // namespace

int main(int argc, char **argv)
{
	std::string rom_path, input_path, out_dir, save_path, lang_path, game, keys_path, bot_spec, bot_log_path,
		record_path;
	std::vector<std::string> packs;
	long frames = -1, every = 1, max_png = 40;
	bool pin = false;
	std::set<long> png_at;
	for (int i = 1; i < argc; ++i) {
		const std::string a = argv[i];
		auto next = [&]() { return std::string(argv[++i]); };
		if (i + 1 >= argc && a != "--pin") {
			std::fputs(kUsage, stderr);
			return 1;
		}
		if (a == "--rom") rom_path = next();
		else if (a == "--input") input_path = next();
		else if (a == "--out") out_dir = next();
		else if (a == "--save") save_path = next();
		else if (a == "--lang") lang_path = next();
		else if (a == "--gfx") packs.push_back(next());
		else if (a == "--game") game = next();
		else if (a == "--keys") keys_path = next();
		else if (a == "--frames") frames = std::atol(argv[++i]);
		else if (a == "--every") every = std::max(1L, std::atol(argv[++i]));
		else if (a == "--max-png") max_png = std::atol(argv[++i]);
		else if (a == "--png-at") png_at = parse_frames(argv[++i]);
		else if (a == "--bot") bot_spec = next();
		else if (a == "--bot-log") bot_log_path = next();
		else if (a == "--record") record_path = next();
		else if (a == "--pin") pin = true;
		else {
			std::fputs(kUsage, stderr);
			return 1;
		}
	}
	if (rom_path.empty() || keys_path.empty() || out_dir.empty() || (input_path.empty() && bot_spec.empty())) {
		std::fputs(kUsage, stderr);
		return 1;
	}
	std::ifstream f(rom_path, std::ios::binary);
	if (!f) {
		std::fprintf(stderr, "cannot open %s\n", rom_path.c_str());
		return 1;
	}
	std::vector<uint8_t> rom((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	std::string err;

	// Japanese keys.
	std::unordered_map<uint64_t, KeyInfo> keys;
	std::vector<std::string> items;
	{
		std::ifstream kf(keys_path);
		if (!kf) {
			std::fprintf(stderr, "cannot open %s\n", keys_path.c_str());
			return 1;
		}
		std::map<std::string, int> item_index;
		std::string kind, key, what;
		while (kf >> kind >> key >> what) {
			const uint64_t k = std::strtoull(key.c_str(), nullptr, 16);
			if (kind == "g") {
				keys.emplace(k, KeyInfo{ 'g', int(std::strtol(what.c_str(), nullptr, 16)) });
			} else if (kind == "p") {
				auto [it, added] = item_index.emplace(what, int(items.size()));
				if (added)
					items.push_back(what);
				keys.emplace(k, KeyInfo{ 'p', it->second, {} });  // a key in two items: the first one named
			} else if (kind == "q") {
				// "q KEY ITEM@PLANE:CELL,PLANE:CELL...": a position-keyed picture key (plane 1 or 2)
				const size_t at = what.find('@');
				const std::string name = what.substr(0, at);
				auto [it, added] = item_index.emplace(name, int(items.size()));
				if (added)
					items.push_back(name);
				KeyInfo ki{ 'p', it->second, {} };
				if (at != std::string::npos) {
					std::stringstream cs(what.substr(at + 1));
					std::string one;
					while (std::getline(cs, one, ',')) {
						const size_t colon = one.find(':');
						if (colon == std::string::npos)
							continue;
						ki.cells.push_back((std::atoi(one.c_str()) - 1) << 10 | std::atoi(one.c_str() + colon + 1));
					}
				}
				auto [kit, kadded] = keys.emplace(k, ki);
				if (!kadded && !kit->second.cells.empty())
					kit->second.cells.insert(kit->second.cells.end(), ki.cells.begin(), ki.cells.end());
			}
		}
	}

	ngpc::InputScript script;
	if (!input_path.empty() && !script.load(input_path, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	if (frames < 0) {
		frames = 1200;
		if (!input_path.empty()) {
			std::ifstream in(input_path);
			std::string line;
			while (std::getline(in, line)) {
				unsigned long n = 0;
				if (std::sscanf(line.c_str(), "# end: frame %lu", &n) == 1)
					frames = long(n);
			}
		}
	}

	cf2::gfx::Pack pack;
	for (const std::string &p : packs) {
		cf2::gfx::Pack one;
		if (!one.load(p, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
		pack.merge(one);
	}
	cf2::game::l10n::Language lang;
	const bool use_lang = !lang_path.empty();
	if (use_lang) {
		if (!lang.load(lang_path, rom, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
		bool found = false;
		if (!cf2::gfx::load_language_graphics(lang_path, pack, &found, &err)) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
		const auto &r = lang.report();
		std::printf("language %s: %d translated, %d empty, %d failed%s\n", lang.code().c_str(), r.translated, r.empty,
		            r.failed, found ? ", override packs from \"graphics\"" : "");
		for (const std::string &msg : r.messages)
			if (msg.find("layout") != std::string::npos || msg.find("name") != std::string::npos)
				std::printf("  %s\n", msg.c_str());
	}

	ngpc::Options opt;
	if (pin)
		opt.pin_read_pcs = { 0x2006E3, 0x2006E7, 0x200712, 0x200716, 0x20293F, 0x202945 };
	ngpc::Machine m(opt);
	if (!m.load_rom(rom, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	if (!save_path.empty() && !m.flash(0).load_dirty(save_path)) {
		std::fprintf(stderr, "cannot read save %s\n", save_path.c_str());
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
		m.flash(1).attach(cf2::game::l10n::chip_image(lang));  // after reset, as cf2 does
		cf2::game::l10n::set_active(&lang);
		if (game.empty())
			game = "all";
	}
	if (!game.empty() && !cf2rt::use_game_code(rt, game, false, &err)) {
		std::fprintf(stderr, "%s\n", err.c_str());
		return 1;
	}
	std::unique_ptr<cf2::gfx::TileOverrides> ovr;
	ViewHook hook;
	if (!pack.items().empty()) {
		ovr = std::make_unique<cf2::gfx::TileOverrides>(pack);
		hook.inner = ovr.get();
		std::printf("override packs: %zu items\n", pack.items().size());
	}
	m.video().render_hook = &hook;

	std::unique_ptr<cf2bot::Bot> bot;
	std::FILE *bot_log = nullptr;
	cf2bot::ScriptRecorder recorder;
	BotView view;
	view.m = &m;
	if (use_lang)
		view.build(lang, rom);
	const cf2bot::Memory bot_mem([&view](uint32_t a) { return view.peek(a); });
	if (!bot_spec.empty()) {
		if (!bot_log_path.empty() && !(bot_log = std::fopen(bot_log_path.c_str(), "w"))) {
			std::fprintf(stderr, "cannot write %s\n", bot_log_path.c_str());
			return 1;
		}
		bot = cf2bot::make_bot(bot_spec, bot_log, &err);
		if (!bot) {
			std::fprintf(stderr, "%s\n", err.c_str());
			return 1;
		}
		if (!record_path.empty() && !recorder.open(record_path, "recorded by cf2-l10n-leftover --bot " + bot_spec))
			return 1;
	}

	cf2::game::l10n::audit() = cf2::game::l10n::Audit();
	cf2::game::l10n::audit().on = true;
	std::map<uint32_t, long> rom_text_first;

	fs::create_directories(out_dir);
	// A hit: kind, glyph/item, layer, x, y.
	using Hit = std::tuple<char, int, char, int, int>;
	struct Segment {
		long first, last, frames;
		std::vector<Hit> hits;
		std::string png;
	};
	std::vector<Segment> segs;
	std::vector<Hit> prev;
	long checked = 0, dirty = 0, pngs = 0;
	std::vector<uint16_t> a, b;
	std::array<uint8_t, 0x2000> drawn{}, masked{};
	std::array<int, 512> slot_kind{};  // -1 none, else index into slot_info
	std::array<KeyInfo, 512> slot_info{};
	std::array<uint8_t, 0x2000> last_drawn{};
	bool primed = false;
	uint8_t pad = 0;
	long fr = 0;
	for (; fr < frames && !m.shutdown_requested(); ++fr) {
		pad = input_path.empty() ? 0 : script.buttons_at(uint64_t(fr));
		if (bot)
			pad = bot->next(bot_mem, uint64_t(fr), pad);
		if (bot && !record_path.empty())
			recorder.frame(uint64_t(fr), pad);
		m.set_pad(pad);
		m.run_frame();
		for (const auto &[src, s] : cf2::game::l10n::audit().rom_text)
			rom_text_first.emplace(src, fr);
		if (bot && bot->done())
			break;
		if (fr % every != 0 && !png_at.count(fr))
			continue;
		++checked;
		ngpc::K2GE &k = m.video();
		hook.forced = nullptr;
		hook.before_line(0, k);  // brings the override shadow up to date
		const uint8_t *chars = hook.chars ? hook.chars : &k.vram[0x2000];
		std::memcpy(drawn.data(), chars, drawn.size());
		std::set<int> cand;
		for (int s = 0; s < 512; ++s) {
			if (!primed || std::memcmp(&drawn[size_t(s) * 16], &last_drawn[size_t(s) * 16], 16) != 0) {
				auto it = keys.find(fnv(&drawn[size_t(s) * 16]));
				slot_kind[size_t(s)] = it == keys.end() ? -1 : 0;
				if (it != keys.end())
					slot_info[size_t(s)] = it->second;
			}
		}
		last_drawn = drawn;
		primed = true;
		const std::vector<Cell> cells = visible_cells(k);
		for (const Cell &c : cells)
			if (slot_kind[size_t(c.slot)] >= 0)
				cand.insert(c.slot);
		std::vector<Hit> hits;
		if (!cand.empty()) {
			render(k, a);
			masked = drawn;
			for (int s : cand)
				std::memset(&masked[size_t(s) * 16], 0, 16);
			hook.forced = masked.data();
			render(k, b);
			hook.forced = nullptr;
			hook.before_line(0, k);
			for (const Cell &c : cells) {
				if (!cand.count(c.slot))
					continue;
				// visible: blanking the slot changes a pixel, and the cell is not one colour on
				// screen (a glyph drawn with ink = paper shows nothing)
				int changed = 0;
				bool one_colour = true;
				// (the one-colour test reads the frame the machine drew: the re-render uses the
				// end-of-frame registers, which a raster split can make differ)
				const uint32_t *fb = m.framebuffer();
				const uint32_t first = fb[size_t(std::max(0, c.y)) * ngpc::kScreenW + size_t(std::max(0, c.x))];
				for (int y = std::max(0, c.y); y < std::min(ngpc::kScreenH, c.y + 8); ++y)
					for (int x = std::max(0, c.x); x < std::min(ngpc::kScreenW, c.x + 8); ++x) {
						const size_t i = size_t(y) * ngpc::kScreenW + size_t(x);
						changed |= a[i] != b[i];
						one_colour &= fb[i] == first;
					}
				const KeyInfo &ki = slot_info[size_t(c.slot)];
				if (!ki.cells.empty() && std::find(ki.cells.begin(), ki.cells.end(), c.cell) == ki.cells.end())
					continue;  // a position-keyed tile somewhere else: not this item
				if (changed && !one_colour) {
					hits.emplace_back(ki.kind, ki.id, c.layer, c.x, c.y);
				}
			}
			std::sort(hits.begin(), hits.end());
			hits.erase(std::unique(hits.begin(), hits.end()), hits.end());
		}
		if (!hits.empty())
			++dirty;
		const bool want_png = png_at.count(fr) != 0;
		if (hits != prev || segs.empty() || want_png) {
			if (!hits.empty() || want_png) {
				Segment sg{ fr, fr, 1, hits, "" };
				// a PNG for the first frame of a segment whose hit set is new in kind/position
				bool novel = true;
				for (auto it = segs.rbegin(); it != segs.rend() && it - segs.rbegin() < 50; ++it)
					if (it->hits.size() == hits.size() && !it->png.empty()) {
						size_t same = 0;
						for (size_t i = 0; i < hits.size(); ++i)
							same += std::get<0>(it->hits[i]) == std::get<0>(hits[i]) &&
							        std::get<1>(it->hits[i]) == std::get<1>(hits[i]);
						if (same == hits.size())
							novel = false;
					}
				if ((want_png || (novel && pngs < max_png))) {
					char name[64];
					std::snprintf(name, sizeof name, "j_%06ld.png", fr);
					std::vector<uint32_t> img(size_t(2 * ngpc::kScreenW) * ngpc::kScreenH);
					const uint32_t *fb = m.framebuffer();
					for (int y = 0; y < ngpc::kScreenH; ++y)
						for (int x = 0; x < ngpc::kScreenW; ++x) {
							img[size_t(y) * 2 * ngpc::kScreenW + size_t(x)] = fb[size_t(y) * ngpc::kScreenW + size_t(x)];
							img[size_t(y) * 2 * ngpc::kScreenW + ngpc::kScreenW + size_t(x)] =
								fb[size_t(y) * ngpc::kScreenW + size_t(x)];
						}
					for (const Hit &h : hits) {
						const uint32_t col = std::get<0>(h) == 'g' ? 0xFF2020u : 0xFFE000u;
						const int hx = std::get<3>(h), hy = std::get<4>(h);
						for (int d = 0; d < 8; ++d)
							for (auto [x, y] : { std::pair{ hx + d, hy }, std::pair{ hx + d, hy + 7 },
							                     std::pair{ hx, hy + d }, std::pair{ hx + 7, hy + d } })
								if (x >= 0 && x < ngpc::kScreenW && y >= 0 && y < ngpc::kScreenH)
									img[size_t(y) * 2 * ngpc::kScreenW + ngpc::kScreenW + size_t(x)] = col;
					}
					ngpc::write_png((fs::path(out_dir) / name).string(), img.data(), 2 * ngpc::kScreenW,
					                ngpc::kScreenH);
					sg.png = name;
					++pngs;
				}
				segs.push_back(sg);
			}
			prev = hits;
		} else if (!hits.empty()) {
			segs.back().last = fr;
			++segs.back().frames;
		}
	}
	if (bot) {
		const std::string r = bot->report();
		if (!r.empty())
			std::printf("%s\n", r.c_str());
		if (!record_path.empty())
			recorder.close(uint64_t(fr));
		if (bot_log)
			std::fclose(bot_log);
	}

	FILE *o = std::fopen((fs::path(out_dir) / "leftover.json").string().c_str(), "w");
	if (!o) {
		std::fprintf(stderr, "cannot write %s/leftover.json\n", out_dir.c_str());
		return 1;
	}
	std::fprintf(o, "{\"script\": \"%s\", \"bot\": \"%s\", \"language\": \"%s\", \"frames\": %ld, \"every\": %ld, "
	                "\"checked\": %ld, \"frames_with_japanese\": %ld,\n \"items\": [",
	             input_path.c_str(), bot_spec.c_str(), use_lang ? lang.code().c_str() : "ja", fr, every, checked, dirty);
	for (size_t i = 0; i < items.size(); ++i)
		std::fprintf(o, "%s\"%s\"", i ? ", " : "", items[i].c_str());
	std::fprintf(o, "],\n \"pack_items_shown\": [");
	if (ovr) {
		bool first = true;
		for (size_t i = 0; i < pack.items().size(); ++i)
			if (ovr->ever_active()[i]) {
				std::fprintf(o, "%s\"%s\"", first ? "" : ", ", pack.items()[i].id.c_str());
				first = false;
			}
	}
	std::fprintf(o, "],\n \"rom_text\": [");
	bool first = true;
	for (const auto &[src, s] : cf2::game::l10n::audit().rom_text) {
		std::fprintf(o, "%s\n  {\"src\": \"0x%06X\", \"draws\": %llu, \"first_frame\": %ld, \"bytes\": \"", first ? "" : ",",
		             src, (unsigned long long)s.draws, rom_text_first[src]);
		for (uint8_t byte : s.bytes)
			std::fprintf(o, "%02X", byte);
		std::fprintf(o, "\"}");
		first = false;
	}
	std::fprintf(o, "],\n \"segments\": [");
	for (size_t i = 0; i < segs.size(); ++i) {
		const Segment &s = segs[i];
		std::fprintf(o, "%s\n  {\"first\": %ld, \"last\": %ld, \"frames\": %ld, \"png\": \"%s\", \"hits\": [", i ? "," : "",
		             s.first, s.last, s.frames, s.png.c_str());
		for (size_t j = 0; j < s.hits.size(); ++j) {
			const auto &[kind, id, layer, x, y] = s.hits[j];
			std::fprintf(o, "%s[\"%c\", %d, \"%c\", %d, %d]", j ? ", " : "", kind, id, layer, x, y);
		}
		std::fprintf(o, "]}");
	}
	std::fprintf(o, "]}\n");
	std::fclose(o);
	std::printf("cf2-l10n-leftover: %ld frames, %ld checked, %ld with Japanese on screen, %zu segments, %ld PNGs, "
	            "%zu sources in ROM glyphs -> %s\n",
	            fr, checked, dirty, segs.size(), pngs, cf2::game::l10n::audit().rom_text.size(), out_dir.c_str());
	m.video().render_hook = nullptr;
	rt.detach();
	cf2::game::l10n::set_active(nullptr);
	return 0;
}
