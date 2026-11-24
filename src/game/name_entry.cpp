// SPDX-License-Identifier: MIT
#include "name_entry.h"

#include <algorithm>
#include <utility>

namespace cf2::game::name_entry {

namespace {

constexpr char32_t kSyllableFirst = 0xAC00, kSyllableCount = 11172;
constexpr char32_t kConsFirst = 0x3131, kConsLast = 0x314E;   // compatibility consonants
constexpr char32_t kVowelFirst = 0x314F, kVowelLast = 0x3163;  // compatibility vowels
constexpr char32_t kSpaceCell = 0x2423;                        // OPEN BOX: enters a space

// Per compatibility consonant (U+3131 + i): initial (choseong) index, -1 none,
// and final (jongseong) index, 0 none. Unicode 15, chapter 3.12.
constexpr int kInitial[30] = { 0, 1, -1, 2, -1, -1, 3, 4, 5, -1, -1, -1, -1, -1, -1,
                               -1, 6, 7, 8, -1, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18 };
constexpr int kFinal[30] = { 1, 2, 3, 4, 5, 6, 7, 0, 8, 9, 10, 11, 12, 13, 14,
                             15, 16, 17, 0, 18, 19, 20, 21, 22, 0, 23, 24, 25, 26, 27 };

// Two jamo typed one after the other that make one (a double final consonant
// or a double vowel), or 0.
char32_t combine(char32_t a, char32_t b)
{
	static const std::pair<std::pair<char32_t, char32_t>, char32_t> pairs[] = {
		{ { 0x3131, 0x3145 }, 0x3133 }, { { 0x3134, 0x3148 }, 0x3135 }, { { 0x3134, 0x314E }, 0x3136 },
		{ { 0x3139, 0x3131 }, 0x313A }, { { 0x3139, 0x3141 }, 0x313B }, { { 0x3139, 0x3142 }, 0x313C },
		{ { 0x3139, 0x3145 }, 0x313D }, { { 0x3139, 0x314C }, 0x313E }, { { 0x3139, 0x314D }, 0x313F },
		{ { 0x3139, 0x314E }, 0x3140 }, { { 0x3142, 0x3145 }, 0x3144 },
		{ { 0x3157, 0x314F }, 0x3158 }, { { 0x3157, 0x3150 }, 0x3159 }, { { 0x3157, 0x3163 }, 0x315A },
		{ { 0x315C, 0x3153 }, 0x315D }, { { 0x315C, 0x3154 }, 0x315E }, { { 0x315C, 0x3163 }, 0x315F },
		{ { 0x3161, 0x3163 }, 0x3162 },
	};
	for (const auto &p : pairs)
		if (p.first.first == a && p.first.second == b)
			return p.second;
	return 0;
}

bool is_cons(char32_t c) { return c >= kConsFirst && c <= kConsLast; }
bool is_vowel(char32_t c) { return c >= kVowelFirst && c <= kVowelLast; }

struct RomChar {
	char32_t c;
	uint8_t b;
};
// Characters the ROM font has as one byte below the kana (config/charmap.tbl).
constexpr RomChar kRom[] = {
	{ U' ', 0x40 }, { U'!', 0x21 }, { U'%', 0x25 }, { U'&', 0x26 }, { U'\'', 0x27 }, { U'(', 0x28 },
	{ U')', 0x29 }, { U'+', 0x2B }, { U',', 0x2C }, { U'-', 0x2D }, { U'.', 0x2E }, { U'/', 0x2F },
	{ U':', 0x3A }, { U'?', 0x3F },
};

} // namespace

bool is_jamo(char32_t c) { return is_cons(c) || is_vowel(c); }

uint8_t rom_byte(char32_t c)
{
	if (c >= U'A' && c <= U'Z')
		return uint8_t(0x41 + (c - U'A'));
	if (c >= U'0' && c <= U'9')
		return uint8_t(0x30 + (c - U'0'));
	for (const RomChar &r : kRom)
		if (r.c == c)
			return r.b;
	return 0;
}

std::u32string compose_hangul(const std::u32string &jamo)
{
	std::u32string out;
	char32_t L = 0, V = 0, T = 0, T1 = 0;  // T1: first part of a double final
	auto flush = [&]() {
		if (L && V) {
			const int li = kInitial[L - kConsFirst];
			const int vi = int(V - kVowelFirst);
			const int ti = T ? kFinal[T - kConsFirst] : 0;
			out += kSyllableFirst + char32_t((li * 21 + vi) * 28 + ti);
		} else {
			if (L) out += L;
			if (V) out += V;
		}
		L = V = T = T1 = 0;
	};
	for (char32_t c : jamo) {
		if (is_cons(c)) {
			if (L && V && !T && kFinal[c - kConsFirst]) {
				T = c;
			} else if (L && V && T && combine(T, c)) {
				T1 = T;
				T = combine(T, c);
			} else {
				flush();
				if (kInitial[c - kConsFirst] >= 0)
					L = c;
				else
					out += c;  // a double consonant that cannot start a syllable
			}
		} else if (is_vowel(c)) {
			if (L && !V) {
				V = c;
			} else if (L && V && !T && combine(V, c)) {
				V = combine(V, c);
			} else if (L && V && T) {
				// The final consonant (or a double final's second part) starts the next syllable.
				char32_t moved = T;
				if (T1) {
					// A double final splits: its second part moves on.
					moved = 0;
					for (char32_t k = kConsFirst; k <= kConsLast; ++k)
						if (combine(T1, k) == T) {
							moved = k;
							break;
						}
					T = T1;
				} else {
					T = 0;
				}
				flush();
				if (moved && kInitial[moved - kConsFirst] >= 0) {
					L = moved;
					V = c;
				} else {
					if (moved) out += moved;
					out += c;
				}
			} else {
				flush();
				out += c;
			}
		} else {
			flush();
			out += c;
		}
	}
	flush();
	return out;
}

bool Alphabet::parse(const l10n::Json &obj, std::string *err)
{
	using l10n::Json;
	m_pages.clear();
	m_extra.clear();
	const std::string compose = obj.get_string("compose", "none");
	if (compose == "none")
		m_compose = Compose::None;
	else if (compose == "hangul")
		m_compose = Compose::Hangul;
	else {
		*err = "name_entry: \"compose\" must be \"none\" or \"hangul\"";
		return false;
	}
	const Json *pages = obj.get("pages");
	if (!pages || pages->type != Json::Array || pages->array.empty()) {
		*err = "name_entry: \"pages\" must be a non-empty array";
		return false;
	}
	for (const Json &p : pages->array) {
		Page page;
		page.label = l10n::utf8_to_u32(p.get_string("label"));
		const Json *rows = p.get("rows");
		if (!rows || rows->type != Json::Array || rows->array.empty()) {
			*err = "name_entry: every page needs \"rows\"";
			return false;
		}
		for (const Json &r : rows->array) {
			if (r.type != Json::String) {
				*err = "name_entry: a row must be a string";
				return false;
			}
			std::u32string row = l10n::utf8_to_u32(r.string);
			for (char32_t &c : row) {
				if (c == U' ')
					c = 0;
				else if (c == kSpaceCell)
					c = U' ';
			}
			for (char32_t c : row) {
				if (!c || rom_byte(c))
					continue;
				if (m_compose == Compose::Hangul && c >= kSyllableFirst && c < kSyllableFirst + kSyllableCount)
					continue;
				if (m_extra.find(c) == std::u32string::npos)
					m_extra += c;
			}
			page.rows.push_back(std::move(row));
		}
		m_pages.push_back(std::move(page));
	}
	const size_t room = m_compose == Compose::Hangul ? size_t(kPackCodes - kHangulLeads) : size_t(kPackCodes);
	if (m_extra.size() > room) {
		*err = "name_entry: " + std::to_string(m_extra.size()) + " characters need a pack code, at most " +
		       std::to_string(room) + " fit";
		return false;
	}
	return true;
}

std::vector<uint8_t> Alphabet::encode_char(char32_t c) const
{
	if (uint8_t b = rom_byte(c))
		return { b };
	if (m_compose == Compose::Hangul && c >= kSyllableFirst && c < kSyllableFirst + kSyllableCount) {
		const unsigned s = unsigned(c - kSyllableFirst);
		return { uint8_t(kPackFirst + s / kPackCodes), uint8_t(kPackFirst + s % kPackCodes) };
	}
	const size_t i = m_extra.find(c);
	if (i == std::u32string::npos)
		return {};
	const int base = m_compose == Compose::Hangul ? kPackFirst + kHangulLeads : kPackFirst;
	return { uint8_t(base + int(i)) };
}

bool Alphabet::encode(const std::u32string &name, size_t max_bytes, std::vector<uint8_t> &out) const
{
	out.clear();
	for (char32_t c : name) {
		const std::vector<uint8_t> b = encode_char(c);
		if (b.empty())
			return false;
		out.insert(out.end(), b.begin(), b.end());
	}
	return out.size() <= max_bytes;
}

std::u32string Alphabet::decode(const uint8_t *bytes, size_t n) const
{
	std::u32string out;
	for (size_t i = 0; i < n && bytes[i]; ++i) {
		const uint8_t b = bytes[i];
		if (b < kPackFirst) {
			char32_t c = 0xFFFD;
			if (b >= 0x41 && b <= 0x5A) c = U'A' + (b - 0x41);
			else if (b >= 0x30 && b <= 0x39) c = U'0' + (b - 0x30);
			else
				for (const RomChar &r : kRom)
					if (r.b == b)
						c = r.c;
			out += c;
			continue;
		}
		if (m_compose == Compose::Hangul && b < kPackFirst + kHangulLeads) {
			if (i + 1 < n && bytes[i + 1] >= kPackFirst) {
				const unsigned s = unsigned(b - kPackFirst) * kPackCodes + unsigned(bytes[i + 1] - kPackFirst);
				out += s < kSyllableCount ? kSyllableFirst + char32_t(s) : char32_t(0xFFFD);
				++i;
			} else {
				out += char32_t(0xFFFD);
			}
			continue;
		}
		const int base = m_compose == Compose::Hangul ? kPackFirst + kHangulLeads : kPackFirst;
		const size_t k = size_t(b - base);
		out += k < m_extra.size() ? m_extra[k] : char32_t(0xFFFD);
	}
	return out;
}

namespace {
// The text a key sequence makes: runs of jamo composed into syllables.
std::u32string render(const std::u32string &keys, Compose mode)
{
	if (mode != Compose::Hangul)
		return keys;
	std::u32string out, run;
	for (char32_t c : keys) {
		if (is_jamo(c)) {
			run += c;
			continue;
		}
		out += compose_hangul(run);
		run.clear();
		out += c;
	}
	return out + compose_hangul(run);
}
} // namespace

bool Editor::fits(const std::u32string &keys) const
{
	std::vector<uint8_t> b;
	return m_abc.encode(render(keys, m_abc.compose()), m_max, b);
}

bool Editor::type(char32_t c)
{
	if (!c)
		return false;
	std::u32string next = m_keys + c;
	if (!fits(next))
		return false;
	m_keys = std::move(next);
	m_text = render(m_keys, m_abc.compose());
	return true;
}

void Editor::erase()
{
	if (!m_keys.empty())
		m_keys.pop_back();
	m_text = render(m_keys, m_abc.compose());
}

std::vector<uint8_t> Editor::bytes() const
{
	std::vector<uint8_t> b;
	m_abc.encode(m_text, m_max, b);
	return b;
}

void Editor::set_text(const std::u32string &text)
{
	m_keys.clear();
	for (char32_t c : text)
		m_keys += m_abc.compose() == Compose::Hangul ? decompose_hangul(c) : std::u32string(1, c);
	m_text = render(m_keys, m_abc.compose());
}

std::u32string decompose_hangul(char32_t c)
{
	if (c < kSyllableFirst || c >= kSyllableFirst + kSyllableCount)
		return std::u32string(1, c);
	const int s = int(c - kSyllableFirst);
	const int li = s / (21 * 28), vi = s / 28 % 21, ti = s % 28;
	std::u32string keys;
	// a jamo made of two typed ones comes back as those two
	auto add = [&](char32_t j) {
		for (char32_t a = kConsFirst; a <= kVowelLast; ++a)
			for (char32_t b = kConsFirst; b <= kVowelLast; ++b)
				if (combine(a, b) == j) {
					keys += a;
					keys += b;
					return;
				}
		keys += j;
	};
	for (int k = 0; k < 30; ++k)
		if (kInitial[k] == li) {
			keys += kConsFirst + char32_t(k);
			break;
		}
	add(kVowelFirst + char32_t(vi));
	if (ti)
		for (int k = 0; k < 30; ++k)
			if (kFinal[k] == ti) {
				add(kConsFirst + char32_t(k));
				break;
			}
	return keys;
}

bool Pack::parse(const l10n::Json &obj, std::string *err)
{
	if (obj.type != l10n::Json::Object) {
		*err = "name_entry must be an object";
		return false;
	}
	if (!alphabet.parse(obj, err))
		return false;
	for (const Page &p : alphabet.pages()) {
		if (p.rows.size() > size_t(kGridRows)) {
			*err = "name_entry: a page has at most 4 rows (the ROM grid)";
			return false;
		}
		for (const std::u32string &r : p.rows)
			if (r.size() > size_t(kMaxGridCols)) {
				*err = "name_entry: a row has at most 19 cells (the screen's width)";
				return false;
			}
	}
	end_label = l10n::utf8_to_u32(obj.get_string("end", "END"));
	return true;
}

int Pack::cols() const
{
	size_t n = size_t(kGridCols);
	for (const Page &p : alphabet.pages())
		for (const std::u32string &r : p.rows)
			n = std::max(n, r.size());
	return int(n);
}

char32_t Pack::cell(int page, int cell) const
{
	const auto &pages = alphabet.pages();
	if (page < 0 || page >= int(pages.size()) || cell < 0)
		return 0;
	const int w = cols();
	const size_t row = size_t(cell / w), col = size_t(cell % w);
	const Page &p = pages[size_t(page)];
	if (row >= p.rows.size() || col >= p.rows[row].size())
		return 0;
	return p.rows[row][col];
}

uint8_t Pack::tag(const uint8_t *name, size_t n) const
{
	uint32_t h = 2166136261u;  // FNV-1a over the alphabet's cells, then the name bytes
	auto mix = [&h](uint32_t v) {
		h ^= v;
		h *= 16777619u;
	};
	for (const Page &p : alphabet.pages())
		for (const std::u32string &r : p.rows)
			for (char32_t c : r)
				mix(uint32_t(c));
	mix(uint32_t(alphabet.compose()));
	for (size_t i = 0; i < n; ++i)
		mix(name[i]);
	return uint8_t(1 + (h ^ (h >> 8) ^ (h >> 16) ^ (h >> 24)) % 255);
}

} // namespace cf2::game::name_entry
