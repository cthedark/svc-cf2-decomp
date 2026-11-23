// SPDX-License-Identifier: MIT
#include "l10n_tags.h"

#include "l10n_json.h"

#include <cstdlib>
#include <cstring>

namespace cf2::game::l10n {

namespace {

struct NamedGlyph {
	const char *name;
	uint16_t glyph;
};
// config/charmap.tbl entries that are not a single character.
const NamedGlyph kGlyphNames[] = {
	{ "sp0", 0x020 }, { "vs", 0x024 },    { "r.", 0x03C },    { "o.", 0x03D },    { "bar", 0x05F },
	{ "([", 0x1B6 },  { "])", 0x1B7 },    { "1E5", 0x1E5 },   { "star2", 0x1E8 }, { "dot2", 0x1EA },
	{ "dot3", 0x1EB }, { "HP", 0x1EF },   { "SP", 0x1FF },    { "200", 0x200 },   { "201", 0x201 },
	{ "202", 0x202 }, { "203", 0x203 },   { "204", 0x204 },   { "205", 0x205 },   { "206", 0x206 },
	{ "207", 0x207 }, { "208", 0x208 },   { "209", 0x209 },   { "20A", 0x20A },   { "20B", 0x20B },
	{ "20C", 0x20C }, { "\xEF\xBD\x92.", 0x23C }, { "\xEF\xBD\x8F.", 0x23D },  // "ｒ." "ｏ."
};

struct NamedInsert {
	const char *name;
	uint8_t code;
};
const NamedInsert kInserts[] = {
	{ "name:player", 0x10 }, { "name:opponent", 0x11 }, { "card:name", 0x12 }, { "card:ability", 0x13 },
	{ "text:ram", 0x14 },    { "text:id", 0x15 },       { "text:3300", 0x16 }, { "text:3400", 0x17 },
	{ "num", 0x18 },         { "num:24", 0x19 },
};

bool numbers(const std::string &arg, int n, uint8_t *out, const std::string &tag, std::string *err)
{
	int got = 0;
	size_t p = 0;
	while (p <= arg.size()) {
		const size_t q = arg.find(',', p);
		const std::string part = arg.substr(p, q == std::string::npos ? std::string::npos : q - p);
		char *end = nullptr;
		const long v = std::strtol(part.c_str(), &end, 0);
		if (part.empty() || *end || v < 0 || v > 255 || got >= n) {
			if (err)
				*err = "{" + tag + "}: " + std::to_string(n) + " numbers 0-255 expected";
			return false;
		}
		out[got++] = uint8_t(v);
		if (q == std::string::npos)
			break;
		p = q + 1;
	}
	if (got != n) {
		if (err)
			*err = "{" + tag + "}: " + std::to_string(n) + " numbers 0-255 expected";
		return false;
	}
	return true;
}

} // namespace

int glyph_by_name(const std::string &name)
{
	for (const NamedGlyph &g : kGlyphNames)
		if (name == g.name)
			return g.glyph;
	return -1;
}

bool parse_tags(const std::string &utf8, std::vector<Token> &out, std::string *err)
{
	out.clear();
	std::string text;  // pending characters (UTF-8)
	auto flush = [&]() {
		if (!text.empty()) {
			Token t;
			t.kind = Tok::Text;
			t.text = utf8_to_u32(text);
			out.push_back(std::move(t));
			text.clear();
		}
	};
	auto push = [&](Tok k, uint16_t value = 0) {
		flush();
		Token t;
		t.kind = k;
		t.value = value;
		out.push_back(t);
		return &out.back();
	};
	for (size_t i = 0; i < utf8.size();) {
		const char c = utf8[i];
		if (c == '{' && i + 1 < utf8.size() && utf8[i + 1] == '{') {
			text += '{';
			i += 2;
			continue;
		}
		if (c == '}') {
			if (i + 1 < utf8.size() && utf8[i + 1] == '}') {
				text += '}';
				i += 2;
				continue;
			}
			if (err)
				*err = "lone } at byte " + std::to_string(i);
			return false;
		}
		if (c == '\n') {
			push(Tok::Br);
			++i;
			continue;
		}
		if (c == '\r') {
			++i;
			continue;
		}
		if (c != '{') {
			text += c;
			++i;
			continue;
		}
		const size_t close = utf8.find('}', i);
		if (close == std::string::npos) {
			if (err)
				*err = "unclosed tag at byte " + std::to_string(i);
			return false;
		}
		const std::string body = utf8.substr(i + 1, close - i - 1);
		i = close + 1;
		const size_t colon = body.find(':');
		const std::string name = body.substr(0, colon);
		const std::string arg = colon == std::string::npos ? "" : body.substr(colon + 1);
		bool done = false;
		for (const NamedInsert &ins : kInserts)
			if (body == ins.name) {
				push(Tok::Insert, ins.code);
				done = true;
			}
		if (done)
			continue;
		if (body == "br") {
			push(Tok::Br);
		} else if (body == "choice2") {
			push(Tok::Choice2);
		} else if (body == "choice3") {
			push(Tok::Choice3);
		} else if (body == "yesno") {
			push(Tok::YesNo, 0);
		} else if (body == "yesno:no") {
			push(Tok::YesNo, 1);
		} else if (body == "part") {
			push(Tok::Part);
		} else if (name == "speaker" || name == "col") {
			uint8_t v = 0;
			if (!numbers(arg, 1, &v, name, err))
				return false;
			push(name == "speaker" ? Tok::Speaker : Tok::Col, v);
		} else if (name == "menu") {
			Token *t = push(Tok::Menu);
			if (!numbers(arg, 3, t->v, name, err))
				return false;
			if (t->v[0] == 0) {
				if (err)
					*err = "{menu}: count must be 1-255";
				return false;
			}
		} else if (name == "item") {
			Token *t = push(Tok::Item);
			if (!numbers(arg, 6, t->v, name, err))
				return false;
		} else if (name == "code") {
			char *end = nullptr;
			const long v = std::strtol(arg.c_str(), &end, 16);
			if (arg.empty() || *end || v < 0x08 || v >= 0x20 || v == 0x0B) {
				if (err)
					*err = "{code:" + arg + "}: not a plain control code";
				return false;
			}
			push(Tok::Code, uint16_t(v));
		} else if (name == "g") {
			long g = -1;
			if (arg.size() > 2 && arg[0] == '0' && (arg[1] == 'x' || arg[1] == 'X')) {
				char *end = nullptr;
				g = std::strtol(arg.c_str() + 2, &end, 16);
				if (*end)
					g = -1;
			} else {
				g = glyph_by_name(arg);
			}
			if (g < 0x0F || g > 0x2EF || (g >= 0x10 && g < 0x20)) {
				if (err)
					*err = "{g:" + arg + "}: not a ROM font glyph usable in text";
				return false;
			}
			push(Tok::Glyph, uint16_t(g));
		} else {
			if (err)
				*err = "unknown tag {" + body + "}";
			return false;
		}
	}
	flush();
	return true;
}

uint32_t CharTable::index_of(char32_t c)
{
	const auto it = m_index.find(c);
	if (it != m_index.end())
		return it->second;
	const uint32_t i = uint32_t(m_chars.size());
	m_chars.push_back(c);
	m_index[c] = i;
	return i;
}

int nominal_insert_tiles(uint8_t code)
{
	switch (code) {
	case 0x18:
		return 5;  // {num}: up to 65535
	case 0x19:
		return 8;  // {num:24}
	default:
		return 8;  // names (8 bytes in RAM, 16-byte card fields drawn into 7-8 tiles), inserted strings
	}
}

namespace {

Piece char_piece(char32_t c)
{
	Piece p;
	p.kind = c == U' ' ? Piece::Space : c == 0x200B ? Piece::Zwsp : Piece::Char;
	p.cp = c;
	return p;
}

} // namespace

std::vector<std::vector<Piece>> lines_of(const std::vector<Token> &toks, int part_tiles)
{
	std::vector<std::vector<Piece>> lines(1);
	for (const Token &t : toks) {
		Piece p;
		switch (t.kind) {
		case Tok::Text:
			for (char32_t c : t.text)
				lines.back().push_back(char_piece(c));
			break;
		case Tok::Glyph:
			p.kind = Piece::Tiles;
			p.tiles = 1;
			lines.back().push_back(p);
			break;
		case Tok::Insert:
			p.kind = Piece::Tiles;
			p.tiles = nominal_insert_tiles(uint8_t(t.value));
			lines.back().push_back(p);
			break;
		case Tok::Part:
			p.kind = Piece::Tiles;
			p.tiles = part_tiles;
			lines.back().push_back(p);
			break;
		case Tok::Col:
			p.kind = Piece::Col;
			p.tiles = t.value;
			lines.back().push_back(p);
			break;
		case Tok::Br:
		case Tok::Item:
			if (t.kind == Tok::Br || !lines.back().empty() || lines.size() > 1)
				lines.emplace_back();
			break;
		default:
			break;
		}
	}
	return lines;
}

namespace {

class Encoder {
public:
	Encoder(const font::Chain &f, CharTable &chars, Encoded &out, std::string *err)
	    : m_font(f), m_chars(chars), m_out(out), m_err(err)
	{
	}

	void byte(uint8_t b) { m_out.bytes.push_back(b); }
	void glyph(uint16_t g)
	{
		if (g >= 0x100) {
			byte(uint8_t(g >> 8));
			byte(uint8_t(g));
		} else {
			byte(uint8_t(g));
		}
	}
	void text(const std::u32string &s)
	{
		for (char32_t c : s) {
			if (c != U' ' && c != 0x200B && !m_font.find(c))
				m_out.missing.push_back(c);
			const uint32_t i = m_chars.index_of(c);
			m_out.chars.emplace_back(uint32_t(m_out.bytes.size()), c);
			glyph(uint16_t(kCharGlyphFirst + i % kCharGlyphCount));
			m_line.push_back(char_piece(c));
		}
	}
	void tiles_piece(int n)
	{
		Piece p;
		p.kind = Piece::Tiles;
		p.tiles = n;
		m_line.push_back(p);
	}
	bool col(int n)
	{
		if (n > kMaxCol)
			return fail("{col:" + std::to_string(n) + "}: at most " + std::to_string(kMaxCol));
		if (m_open)
			return fail("{col:" + std::to_string(n) + "} after an insert of unknown width");
		const int used = measure(m_line, m_font);
		if (used > n)
			return fail("{col:" + std::to_string(n) + "}: the line is already " + std::to_string(used) + " tiles");
		glyph(uint16_t(kColGlyph + n));
		Piece p;
		p.kind = Piece::Col;
		p.tiles = n;
		m_line.push_back(p);
		return true;
	}
	void new_line()
	{
		m_line.clear();
		m_open = false;
	}
	void opened() { m_open = true; }
	int line_tiles() const { return measure(m_line, m_font); }
	bool fail(const std::string &what)
	{
		if (m_err)
			*m_err = what;
		return false;
	}

private:
	const font::Chain &m_font;
	CharTable &m_chars;
	Encoded &m_out;
	std::string *m_err;
	std::vector<Piece> m_line;  // the current line so far, to check {col}
	bool m_open = false;        // an insert of unknown width is on this line
};

} // namespace

bool encode(const std::vector<Token> &toks, const font::Chain &f, CharTable &chars, Form form, int fixed,
            Encoded &out, std::string *err)
{
	out = Encoded();
	Encoder e(f, chars, out, err);
	bool in_menu = false, first_item = true;
	for (const Token &t : toks) {
		if (form == Form::Plain) {
			const bool ok = t.kind == Tok::Text || t.kind == Tok::Glyph || t.kind == Tok::Col ||
			                (t.kind == Tok::Insert && t.value == 0x10);
			if (!ok)
				return e.fail("only characters, {g:}, {col:} and {name:player} are allowed here");
		} else if (form == Form::Ram) {
			const bool ok = t.kind == Tok::Text || t.kind == Tok::Glyph || t.kind == Tok::Col || t.kind == Tok::Part;
			if (!ok)
				return e.fail("only characters, {g:}, {col:} and {part} are allowed here");
		} else if (t.kind == Tok::Part) {
			return e.fail("{part} is only for ram.* keys");
		}
		switch (t.kind) {
		case Tok::Text:
			e.text(t.text);
			break;
		case Tok::Glyph:
			e.glyph(t.value);
			e.tiles_piece(1);
			break;
		case Tok::Part:
			e.glyph(kPartGlyph);
			e.tiles_piece(8);
			e.opened();
			break;
		case Tok::Col:
			if (!e.col(t.value))
				return false;
			break;
		case Tok::Br:
			e.byte(0x0B);
			e.new_line();
			break;
		case Tok::Speaker:
			e.byte(0x08);
			e.byte(uint8_t(t.value));
			break;
		case Tok::Choice2:
			e.byte(0x09);
			break;
		case Tok::Choice3:
			e.byte(0x0A);
			break;
		case Tok::YesNo:
			e.byte(t.value ? 0x0D : 0x0C);
			break;
		case Tok::Menu:
			if (in_menu)
				return e.fail("a second {menu} in one string");
			e.byte(0x0E);
			for (int k = 0; k < 3; ++k)
				e.byte(t.v[k]);
			e.byte(0x0B);
			in_menu = true;
			break;
		case Tok::Item:
			if (!in_menu)
				return e.fail("{item} outside a menu");
			if (!first_item)
				e.byte(0x0B);
			first_item = false;
			for (int k = 0; k < 6; ++k)
				e.byte(t.v[k]);
			out.item_label_offset.push_back(uint32_t(out.bytes.size()));
			e.new_line();
			break;
		case Tok::Insert:
			e.byte(uint8_t(t.value));
			e.tiles_piece(nominal_insert_tiles(uint8_t(t.value)));
			e.opened();
			break;
		case Tok::Code:
			e.byte(uint8_t(t.value));
			break;
		}
	}
	if (in_menu)
		e.byte(0x0B);
	out.tiles = e.line_tiles();
	if (fixed > 0) {
		if (out.tiles > fixed)
			return e.fail(std::to_string(out.tiles) + " tiles; this label has exactly " + std::to_string(fixed));
		if (fixed > kMaxCol)
			return e.fail("a fixed label wider than " + std::to_string(kMaxCol) + " tiles");
		e.glyph(uint16_t(kColGlyph + fixed));
	}
	e.byte(0x00);
	return true;
}

} // namespace cf2::game::l10n
