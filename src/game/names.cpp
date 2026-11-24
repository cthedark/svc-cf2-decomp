// SPDX-License-Identifier: MIT
#include "names.h"

#include "display.h"
#include "hires/text_records.h"
#include "l10n.h"
#include "l10n_layout.h"
#include "text.h"

#include <algorithm>

namespace cf2::game::names {

namespace {

constexpr text::Colours kColours{ 1, 3 };  // QWA = 0x0103: the screen's paper and ink
constexpr char32_t kSpaceKey = 0x2423;     // how the cell that enters a space is shown
constexpr int kLabelCols[3] = { 0, 6, 12 };
constexpr int kLabelTiles = 16;

const l10n::Language *lang() { return l10n::active(); }

// The tiles a run of characters takes on a pixel strip, from pixel `pen0`.
std::vector<font::Tile> strip_tiles(const font::Chain &f, const std::u32string &s, int pen0 = 0)
{
	font::Strip strip;
	std::vector<font::Tile> out;
	if (pen0 > 0)
		strip.skip(pen0, out);
	for (char32_t c : s) {
		const font::Glyph &g = f.glyph_or_fallback(c);
		if (c == U' ')
			strip.skip(g.advance, out);
		else
			strip.draw(g, out);
	}
	strip.flush(out);
	return out;
}

font::Tile blank_tile() { return font::tile_of({}); }

// hi-res text draw record (observation only; docs/upscale.md "Hi-res text"): the
// glyphs of `s` from pen `pen0`, as strip_tiles lays them out, drawn into `tiles`.
void record_run(const font::Chain &f, const std::u32string &s, int pen0, const std::vector<uint16_t> &tiles,
                const std::vector<font::Tile> &drawn)
{
	hires::text::Records &rec = hires::text::records();
	if (!rec.on || tiles.empty())
		return;
	const auto run = rec.begin_run(kColours.paper, kColours.ink);
	int pen = pen0;
	for (char32_t c : s) {
		const font::Glyph &g = f.glyph_or_fallback(c);
		const char32_t cp = f.find(c) ? c : f.find(U'?') ? U'?' : 0;
		if (c != U' ' && cp)
			run->glyphs.push_back({ cp, int16_t(pen), g.advance, g.left, g.width });
		pen += g.advance;
	}
	for (size_t i = 0; i < tiles.size() && i < drawn.size(); ++i)
		rec.cell(run, tiles[i], hires::text::recoloured(drawn[i], kColours.paper, kColours.ink));
}

void put(Bus &bus, uint16_t tile, const font::Tile &t)
{
	text::draw_tile(bus, text::tile_address(tile), t, kColours);
	bus.charge(220);
}

// One grid cell: the character centred in its tile (`tile`: where it goes, for the
// hi-res text record).
font::Tile cell_tile(const font::Chain &f, char32_t c, uint16_t tile)
{
	if (!c)
		return blank_tile();
	if (c == U' ')
		c = f.find(kSpaceKey) ? kSpaceKey : U'_';
	const font::Glyph &g = f.glyph_or_fallback(c);
	const int adv = std::min<int>(g.advance, 8);
	const std::vector<font::Tile> t = strip_tiles(f, std::u32string(1, c), (8 - adv) / 2);
	if (t.empty())
		return blank_tile();
	record_run(f, std::u32string(1, c), (8 - adv) / 2, { tile }, { t[0] });
	return t[0];
}

// Characters of a translated string in the overlay (codes and ROM glyph bytes).
std::u32string overlay_chars(Bus &bus, const l10n::Language &l, const name_entry::Alphabet &abc, uint32_t at)
{
	std::u32string out;
	for (int guard = 0; guard < 64; ++guard) {
		const uint8_t b = bus.read8(at);
		if (b == 0)
			break;
		if (b >= 0x01 && b <= 0x07) {
			if (char32_t c = l.char_at(at))
				out += c;
			at += 2;
			continue;
		}
		const uint8_t one[1] = { b };
		out += abc.decode(one, 1);
		++at;
	}
	return out;
}

std::u32string decode_clean(const name_entry::Alphabet &abc, const uint8_t *b, size_t n)
{
	const std::u32string s = abc.decode(b, n);
	if (s.find(char32_t(0xFFFD)) != std::u32string::npos)
		return {};
	return s;
}

// Bytes of a 00-terminated field of at most `n` bytes; `len` = bytes before the 00.
std::vector<uint8_t> field(Bus &bus, uint32_t at, size_t n, size_t &len)
{
	std::vector<uint8_t> b;
	for (len = 0; len < n; ++len) {
		const uint8_t v = bus.read8(at + uint32_t(len));
		if (!v)
			break;
		b.push_back(v);
	}
	return b;
}

} // namespace

const name_entry::Pack *pack()
{
	const l10n::Language *l = lang();
	return l ? l->names() : nullptr;
}

void draw_grid(Bus &bus, const name_entry::Pack &p, int page)
{
	const font::Chain &f = lang()->fonts();
	const int cols = p.cols();
	for (int row = 0; row < name_entry::kGridRows; ++row)
		for (int col = 0; col < cols; ++col) {
			const bool wide = col >= name_entry::kGridCols;
			// (wave 8) columns 17-18: tiles the ROM's 17 x 4 map leaves out, put on
			// the map beside the row (plane 1, palette 0, like the ROM's cells)
			const uint16_t tile = wide ? uint16_t(kWideTile + row * kWideCols + (col - name_entry::kGridCols))
			                           : uint16_t(kGridTile + row * name_entry::kGridCols + col);
			const font::Tile t = cell_tile(f, p.cell(page, row * cols + col), tile);
			put(bus, tile, t);
			if (!wide)
				continue;
			bus.write16(display::record_address(uint8_t(kGridX + col), uint8_t(kGridY + 2 * row)), tile);
		}
}

void draw_labels(Bus &bus, const name_entry::Pack &p, int page)
{
	const font::Chain &f = lang()->fonts();
	const int n = p.page_count();
	const std::u32string labels[3] = { p.alphabet.pages()[size_t((page + 1) % n)].label,
		                               p.alphabet.pages()[size_t((page + n - 1) % n)].label, p.end_label };
	std::vector<font::Tile> line(kLabelTiles, blank_tile());
	for (int k = 0; k < 3; ++k) {
		const int room = (k < 2 ? kLabelCols[k + 1] : kLabelTiles) - kLabelCols[k] - (k < 2 ? 1 : 0);
		const std::vector<font::Tile> t = strip_tiles(f, labels[k]);
		std::vector<uint16_t> tiles;
		for (int i = 0; i < room && i < int(t.size()); ++i) {
			line[size_t(kLabelCols[k] + i)] = t[size_t(i)];
			tiles.push_back(uint16_t(kLabelTile + kLabelCols[k] + i));
		}
		record_run(f, labels[k], 0, tiles, t);
	}
	for (int i = 0; i < kLabelTiles; ++i)
		put(bus, uint16_t(kLabelTile + i), line[size_t(i)]);
}

bool draw_text_hook(Bus &bus, uint32_t src, text::TextArea &area, text::TextResult &out)
{
	const name_entry::Pack *p = pack();
	if (!p)
		return false;
	src &= 0xFFFFFF;
	const uint16_t tile = uint16_t(((area.dest & 0xFFFF) - text::kCharRam) / 16);
	for (int k = 0; k < 3; ++k) {
		if (src == kPageStrings[k] && tile == kGridTile) {
			draw_grid(bus, *p, k);
			area.count = area.capacity;
			out = { src, text::TEXT_END, area.count, 0 };
			return true;
		}
		const uint32_t label = bus.read32(text::kStringTable + 4u * uint32_t(kLabelText + k));
		if ((src == label || src == (l10n::remap(label) & 0xFFFFFF)) && tile == kLabelTile) {
			draw_labels(bus, *p, k);
			area.count = area.capacity;
			out = { src, text::TEXT_END, area.count, 0 };
			return true;
		}
	}
	return false;
}

std::u32string buffer_text(Bus &bus, const name_entry::Pack &p)
{
	size_t len = 0;
	const std::vector<uint8_t> b = field(bus, kBuffer, kBufferSize, len);
	return decode_clean(p.alphabet, b.data(), b.size());
}

void write_buffer(Bus &bus, const std::vector<uint8_t> &bytes)
{
	for (size_t i = 0; i <= kBufferSize; ++i)
		bus.write8(kBuffer + uint32_t(i), i < bytes.size() && i < kBufferSize ? bytes[i] : 0);
	bus.charge(200);
}

bool type(Bus &bus, const name_entry::Pack &p, char32_t c, size_t max)
{
	if (!c)
		return false;
	name_entry::Editor e(p.alphabet, max);
	e.set_text(buffer_text(bus, p));
	if (!e.type(c)) {
		// full: the last character is replaced, as the ROM overwrites the last byte
		if (e.text().empty())
			return false;
		const std::u32string keep = e.text().substr(0, e.text().size() - 1);
		e.set_text(keep);
		if (!e.type(c))
			return false;
	}
	write_buffer(bus, e.bytes());
	return true;
}

void erase(Bus &bus, const name_entry::Pack &p, size_t max)
{
	name_entry::Editor e(p.alphabet, max);
	e.set_text(buffer_text(bus, p));
	e.erase();
	write_buffer(bus, e.bytes());
}

int buffer_tiles(Bus &bus, const name_entry::Pack &p)
{
	const std::u32string s = buffer_text(bus, p);
	if (s.empty())
		return 0;
	std::vector<l10n::Piece> line;
	for (char32_t c : s) {
		l10n::Piece pc;
		pc.kind = c == U' ' ? l10n::Piece::Space : l10n::Piece::Char;
		pc.cp = c;
		line.push_back(pc);
	}
	return std::min<int>(l10n::measure(line, lang()->fonts()), int(kBufferSize));
}

void default_name(Bus &bus, const name_entry::Pack &p, uint32_t rom_string, size_t max)
{
	std::vector<uint8_t> bytes;
	const uint32_t t = l10n::remap(rom_string);
	if (l10n::Language::in_overlay(t)) {
		const std::u32string s = overlay_chars(bus, *lang(), p.alphabet, t);
		if (!p.alphabet.encode(s, max, bytes))
			bytes.clear();
	}
	write_buffer(bus, bytes);
}

void tag_player(Bus &bus, const name_entry::Pack &p)
{
	size_t len = 0;
	const std::vector<uint8_t> b = field(bus, kPlayerName, kPlayerNameSize, len);
	bus.write8(kPlayerTag, p.tag(b.data(), b.size()));
}

bool typed(Bus &bus, uint32_t src, std::u32string &chars, uint32_t &tail, uint32_t &end)
{
	const name_entry::Pack *p = pack();
	if (!p)
		return false;
	src &= 0xFFFFFF;
	size_t len = 0;
	if (src == kDeckLabel) {
		// the label starts with one of the decks' names: decode that part
		for (int k = 0; k < kDeckCount; ++k) {
			const std::vector<uint8_t> name = field(bus, kDecks + kDeckStride * uint32_t(k) + kDeckName, kBufferSize, len);
			if (name.empty())
				continue;
			bool same = bus.read8(src + uint32_t(name.size())) != 0;
			for (size_t i = 0; same && i < name.size(); ++i)
				same = bus.read8(src + uint32_t(i)) == name[i];
			if (!same)
				continue;
			chars = decode_clean(p->alphabet, name.data(), name.size());
			if (chars.empty())
				return false;
			tail = src + uint32_t(name.size());
			end = tail;
			while (bus.read8(end) && end < src + 32)
				++end;
			++end;
			return true;
		}
		return false;
	}
	size_t n = 0;
	if (src == kBuffer)
		n = kBufferSize;
	else if (src == kPlayerName)
		n = kPlayerNameSize;
	else if (src >= kDecks + kDeckName && src < kDecks + kDeckStride * kDeckCount &&
	         (src - kDecks - kDeckName) % kDeckStride == 0)
		n = kBufferSize;
	else
		return false;
	const std::vector<uint8_t> b = field(bus, src, n, len);
	if (b.empty())
		return false;
	if (src == kPlayerName && bus.read8(kPlayerTag) != p->tag(b.data(), b.size()))
		return false;
	chars = decode_clean(p->alphabet, b.data(), b.size());
	if (chars.empty())
		return false;
	tail = src + uint32_t(len);
	end = tail + 1;
	return true;
}

} // namespace cf2::game::names
