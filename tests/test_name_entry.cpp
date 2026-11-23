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
