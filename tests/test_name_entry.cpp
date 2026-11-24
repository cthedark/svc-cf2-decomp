// SPDX-License-Identifier: MIT
// Name entry model for language packs (src/game/name_entry.*). ROM-free.
#include "test.h"

#include "game/l10n_json.h"
#include "game/name_entry.h"

#include <string>

using namespace cf2::game;
using name_entry::Alphabet;
using name_entry::Editor;

namespace {
Alphabet parse(const std::string &json)
{
	l10n::Json doc;
	std::string err;
	Alphabet a;
	CHECK(l10n::parse_json(json, doc, &err));
	CHECK(a.parse(doc, &err));
	return a;
}
} // namespace

TEST_SUITE(name_entry_latin)
{
	const Alphabet a = parse(R"({"pages":[{"label":"ABC","rows":["ABCDEFGHIJ","KLMNOPQRST","UVWXYZ \u2423-."]},
	                                      {"label":"abc","rows":["abcdefghij","klmnopqrst","uvwxyz"]}]})");
	CHECK_EQ(a.pages().size(), size_t(2));
	CHECK(a.pages()[0].rows[2][6] == 0);     // a space in a row string is an empty cell
	CHECK(a.pages()[0].rows[2][7] == U' ');  // OPEN BOX enters a space
	// Capitals keep the ROM's own bytes, so the name is valid without the pack.
	std::vector<uint8_t> b;
	CHECK(a.encode(U"RIKU", 5, b));
	CHECK(b == (std::vector<uint8_t>{ 0x52, 0x49, 0x4B, 0x55 }));
	// Lowercase gets pack codes from 0x60, in grid order.
	CHECK(a.encode(U"Ab z", 5, b));
	CHECK(b == (std::vector<uint8_t>{ 0x41, 0x61, 0x40, 0x60 + 25 }));
	CHECK(a.decode(b.data(), b.size()) == U"Ab z");
	CHECK(!a.encode(U"ABCDEF", 5, b));  // longer than the field
	CHECK(!a.encode(U"é", 5, b));       // not in the alphabet
	// Editing: typing past the field is refused, erase takes one back.
	Editor e(a, 5);
	for (char32_t c : std::u32string(U"Ryoko!"))
		e.type(c);
	CHECK(e.text() == U"Ryoko");
	e.erase();
	CHECK(e.text() == U"Ryok");
	CHECK(e.bytes().size() == size_t(4));
	CHECK(!e.type(U'#'));
}

TEST_SUITE(name_entry_hangul)
{
	using name_entry::compose_hangul;
	CHECK(compose_hangul(U"\u314E\u314F\u3134\u3131\u3161\u3139") == U"\uD55C\uAE00");  // ㅎㅏㄴㄱㅡㄹ -> 한글
	CHECK(compose_hangul(U"\u3131\u314F\u3142\u3145") == U"\uAC12");                  // ㄱㅏㅂㅅ -> 값
	CHECK(compose_hangul(U"\u3131\u314F\u3142\u3145\u3163") == U"\uAC11\uC2DC");      // ㄱㅏㅂㅅㅣ -> 갑시
	CHECK(compose_hangul(U"\u3147\u3157\u314F") == U"\uC640");                        // ㅇㅗㅏ -> 와
	CHECK(compose_hangul(U"\u314F") == U"\u314F");                                    // a lone vowel stays
	const Alphabet a = parse(R"({"compose":"hangul","pages":[{"label":"ko","rows":[
	   "\u3131\u3134\u3137\u3139\u3141\u3142\u3145\u3147\u3148\u314A\u314B\u314C\u314D\u314E",
	   "\u314F\u3151\u3153\u3155\u3157\u315B\u315C\u3160\u3161\u3163\u3150\u3154"]},
	   {"label":"ABC","rows":["ABCDEFGHIJ"]}]})");
	Editor e(a, 5);
	for (char32_t c : std::u32string(U"\u314E\u314F\u3134\u3131\u3161\u3139"))
		CHECK(e.type(c));
	CHECK(e.text() == U"\uD55C\uAE00");
	// 한 = U+D55C: syllable 10588 = 66 * 160 + 28 -> 0xA2 0x7C.
	const std::vector<uint8_t> b = e.bytes();
	CHECK_EQ(b.size(), size_t(4));
	CHECK_EQ(b[0], 0xA2);
	CHECK_EQ(b[1], 0x7C);
	CHECK(a.decode(b.data(), b.size()) == U"\uD55C\uAE00");
	// erase takes back one jamo: 글 -> 그
	e.erase();
	CHECK(e.text() == U"\uD55C\uADF8");
	// A third syllable needs 2 more bytes: 6 > 5, refused.
	e.type(U'\u3139');
	CHECK(!e.type(U'\u3147') || e.bytes().size() <= 5);
	CHECK(e.bytes().size() <= 5);
	// Every stored byte is a valid ROM glyph (no 0x00-0x1F control bytes).
	for (uint8_t x : e.bytes())
		CHECK(x >= 0x20);
}

// The screen model (names worker): editing a stored name, the ROM grid's
// size, the player-name tag.
TEST_SUITE(name_entry_screen)
{
	using name_entry::decompose_hangul;
	using name_entry::Pack;
	CHECK(decompose_hangul(U'\uD55C') == U"\u314E\u314F\u3134");        // 한 -> ㅎㅏㄴ
	CHECK(decompose_hangul(U'\uAC12') == U"\u3131\u314F\u3142\u3145");  // 값 -> ㄱㅏㅂㅅ (double final)
	CHECK(decompose_hangul(U'\uC640') == U"\u3147\u3157\u314F");        // 와 -> ㅇㅗㅏ (double vowel)
	CHECK(decompose_hangul(U'A') == U"A");
	auto pack = [](const std::string &json, bool ok) {
		l10n::Json doc;
		std::string err;
		Pack p;
		CHECK(l10n::parse_json(json, doc, &err));
		CHECK(p.parse(doc, &err) == ok);
		return p;
	};
	const Pack ko = pack(R"({"compose":"hangul","end":"끝","pages":[{"label":"자모","rows":[
	   "\u3131\u3134\u3137\u3139\u3141\u3142\u3145\u3147\u3148\u314A\u314B\u314C\u314D\u314E",
	   "\u314F\u3151\u3153\u3155\u3157\u315B\u315C\u3160\u3161\u3163\u3150\u3154"]},
	   {"label":"ABC","rows":["ABCDEFGHIJ"]}]})", true);
	CHECK(ko.end_label == U"\uB05D");
	CHECK(ko.cell(0, 0) == U'\u3131');
	CHECK(ko.cell(0, 17) == U'\u314F');  // row 1 starts at cell 17
	CHECK(ko.cell(0, 13) == U'\u314E');
	CHECK(ko.cell(0, 14) == 0);          // past the row: empty
	CHECK(ko.cell(1, 0) == U'A');
	CHECK(ko.cell(2, 0) == 0);           // no such page
	// A stored name edits on: 한 + ㄱ + ㅡ -> 한그 (the ㄱ does not join 한's final ㄴ)
	Editor e(ko.alphabet, 5);
	e.set_text(U"\uD55C");
	CHECK(e.type(U'\u3131'));
	CHECK(e.type(U'\u3161'));
	CHECK(e.text() == U"\uD55C\uADF8");
	// ... and a final consonant moves on when a vowel follows: 각 + ㅏ -> 가가
	e.set_text(U"\uAC01");
	CHECK(e.type(U'\u314F'));
	CHECK(e.text() == U"\uAC00\uAC00");
	// erase on a stored syllable takes back its last jamo: 값 -> 갑
	e.set_text(U"\uAC12");
	e.erase();
	CHECK(e.text() == U"\uAC11");
	// The grid: 4 rows of 17 (the ROM's), or up to 19 columns (wave 8, cursor.h).
	pack(R"({"pages":[{"label":"x","rows":["A","B","C","D","E"]}]})", false);
	pack(R"({"pages":[{"label":"x","rows":["ABCDEFGHIJKLMNOPQRST"]}]})", false);
	const Pack wide = pack(R"({"pages":[{"label":"x","rows":["ABCDEFGHIJKLMNOPQRS","T"]}]})", true);
	CHECK(wide.cols() == 19);
	CHECK(wide.cell(0, 18) == U'S');
	CHECK(wide.cell(0, 19) == U'T');
	CHECK(wide.cell(0, 20) == 0);
	const Pack latin = pack(R"({"pages":[{"label":"ABC","rows":["ABCDEFGHIJKLMNOPQ"]}]})", true);
	CHECK(latin.cols() == 17);
	CHECK(latin.end_label == U"END");
	// The tag is never 0 and follows both the alphabet and the name's bytes.
	const uint8_t riku[] = { 0x52, 0x49, 0x4B, 0x55 }, rika[] = { 0x52, 0x49, 0x4B, 0x41 };
	CHECK(ko.tag(riku, 4) != 0);
	CHECK(ko.tag(riku, 4) == ko.tag(riku, 4));
	CHECK(ko.tag(riku, 4) != ko.tag(rika, 4) || latin.tag(riku, 4) != latin.tag(rika, 4));
	CHECK(ko.tag(riku, 4) != latin.tag(riku, 4) || ko.tag(rika, 4) != latin.tag(rika, 4));
}

// The pack's screen and typed names (src/game/names.*) on a flat memory, with a
// made-up pack and a two-glyph font; ROM-free.
#include "game/l10n.h"
#include "game/names.h"

namespace {
class FlatBus : public Bus {
public:
	std::vector<uint8_t> mem = std::vector<uint8_t>(0x1000000, 0);
	uint8_t read8(uint32_t a) override { return mem[a & 0xFFFFFF]; }
	void write8(uint32_t a, uint8_t v) override { mem[a & 0xFFFFFF] = v; }
};
} // namespace

TEST_SUITE(name_entry_pack)
{
	l10n::Json doc;
	std::string err;
	CHECK(l10n::parse_json(R"({"format":"cf2-l10n/1","language":"xx","strings":{},
	  "name_entry":{"compose":"hangul","pages":[{"label":"ko","rows":[
	   "\u3131\u3134\u3137\u3139\u3141\u3142\u3145\u3147\u3148\u314A\u314B\u314C\u314D\u314E",
	   "\u314F\u3151\u3153\u3155\u3157\u315B\u315C\u3160\u3161\u3163\u3150\u3154"]},
	   {"label":"ABC","rows":["ABCDEFGHIJ"]}]}})", doc, &err));
	font::Font f;
	CHECK(f.parse_hex8("0041:8:7E81818181FF8181\n3131:8:FF01010101010101\n", &err));
	font::Chain chain;
	chain.add(f);
	l10n::Language lang;
	CHECK(lang.build(doc, chain, std::vector<uint8_t>(0x200000, 0), &err));
	CHECK(lang.names() != nullptr);
	l10n::set_active(&lang);
	FlatBus bus;
	const name_entry::Pack &p = *names::pack();
	// typing ㅎ ㅏ ㄴ into the buffer stores 한 as two bytes; B takes back ㄴ
	CHECK(names::type(bus, p, p.cell(0, 13), 5));
	CHECK(names::type(bus, p, p.cell(0, 17), 5));
	CHECK(names::type(bus, p, p.cell(0, 1), 5));
	CHECK_EQ(bus.read8(names::kBuffer), 0xA2);
	CHECK_EQ(bus.read8(names::kBuffer + 1), 0x7C);
	CHECK_EQ(bus.read8(names::kBuffer + 2), 0);
	CHECK(names::buffer_text(bus, p) == U"\uD55C");
	CHECK_EQ(names::buffer_tiles(bus, p), 1);
	names::erase(bus, p, 5);
	CHECK(names::buffer_text(bus, p) == U"\uD558");  // 하
	CHECK(!names::type(bus, p, 0, 5));               // an empty cell enters nothing
	// a full name: the last character is replaced
	names::write_buffer(bus, { 0x41, 0x41, 0x41, 0x41, 0x41 });
	CHECK(names::type(bus, p, U'B', 5));
	CHECK_EQ(bus.read8(names::kBuffer + 4), 0x42);
	// the buffer is drawn with the pack's characters; the player's name only with its tag
	std::u32string chars;
	uint32_t tail = 0, end = 0;
	CHECK(names::typed(bus, names::kBuffer, chars, tail, end));
	CHECK(chars == U"AAAAB");
	for (uint32_t i = 0; i < 5; ++i)
		bus.write8(names::kPlayerName + i, bus.read8(names::kBuffer + i));
	CHECK(!names::typed(bus, names::kPlayerName, chars, tail, end));  // tag 0: the ROM's glyphs
	names::tag_player(bus, p);
	CHECK(bus.read8(names::kPlayerTag) != 0);
	CHECK(names::typed(bus, names::kPlayerName, chars, tail, end));
	CHECK_EQ(end, names::kPlayerName + 6);
	bus.write8(names::kPlayerName + 4, 0x43);  // typed again without the pack: the tag no longer matches
	CHECK(!names::typed(bus, names::kPlayerName, chars, tail, end));
	// a deck name decodes; the deck label decodes its name part and keeps the rest
	const uint32_t deck = names::kDecks + 2 * names::kDeckStride + names::kDeckName;
	bus.write8(deck, 0xA2);
	bus.write8(deck + 1, 0x7C);
	CHECK(names::typed(bus, deck, chars, tail, end));
	CHECK(chars == U"\uD55C");
	const uint8_t label[] = { 0xA2, 0x7C, 0xF4, 0xE6, 0xB6, 0 };
	for (uint32_t i = 0; i < sizeof label; ++i)
		bus.write8(names::kDeckLabel + i, label[i]);
	CHECK(names::typed(bus, names::kDeckLabel, chars, tail, end));
	CHECK_EQ(tail, names::kDeckLabel + 2);
	CHECK_EQ(end, names::kDeckLabel + 6);
	// the grid: page 0's first cell has ink, an empty cell is blank paper
	names::draw_grid(bus, p, 0);
	const uint32_t t0 = 0xA000 + 16u * names::kGridTile, t14 = t0 + 16u * 14;
	bool ink = false, blank = true;
	for (uint32_t i = 0; i < 16; ++i) {
		ink |= bus.read8(t0 + i) != bus.read8(t14 + i);
		blank &= bus.read8(t14 + i) == bus.read8(t14);
	}
	CHECK(ink);
	CHECK(blank);
	// without a pack nothing is decoded
	l10n::set_active(nullptr);
	CHECK(!names::typed(bus, names::kBuffer, chars, tail, end));
}
