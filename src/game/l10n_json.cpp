// SPDX-License-Identifier: MIT
#include "l10n_json.h"

#include <cstdlib>

namespace cf2::game::l10n {

const Json *Json::get(const std::string &key) const
{
	for (const auto &kv : object)
		if (kv.first == key)
			return &kv.second;
	return nullptr;
}

std::string Json::get_string(const std::string &key, const std::string &fallback) const
{
	const Json *v = get(key);
	return v && v->type == String ? v->string : fallback;
}

void append_utf8(std::string &out, char32_t cp)
{
	if (cp < 0x80) {
		out += char(cp);
	} else if (cp < 0x800) {
		out += char(0xC0 | (cp >> 6));
		out += char(0x80 | (cp & 0x3F));
	} else if (cp < 0x10000) {
		out += char(0xE0 | (cp >> 12));
		out += char(0x80 | ((cp >> 6) & 0x3F));
		out += char(0x80 | (cp & 0x3F));
	} else {
		out += char(0xF0 | (cp >> 18));
		out += char(0x80 | ((cp >> 12) & 0x3F));
		out += char(0x80 | ((cp >> 6) & 0x3F));
		out += char(0x80 | (cp & 0x3F));
	}
}

std::u32string utf8_to_u32(const std::string &s)
{
	std::u32string out;
	for (size_t i = 0; i < s.size();) {
		const unsigned char c = (unsigned char)s[i];
		int n = 0;
		char32_t cp = 0;
		if (c < 0x80) {
			cp = c;
		} else if ((c & 0xE0) == 0xC0) {
			n = 1;
			cp = c & 0x1F;
		} else if ((c & 0xF0) == 0xE0) {
			n = 2;
			cp = c & 0x0F;
		} else if ((c & 0xF8) == 0xF0) {
			n = 3;
			cp = c & 0x07;
		} else {
			out += U'\uFFFD';
			++i;
			continue;
		}
		if (n > 0 && i + size_t(n) >= s.size()) {  // a sequence cut off by the end
			out += U'\uFFFD';
			break;
		}
		bool ok = true;
		for (int k = 1; k <= n; ++k) {
			const unsigned char d = (unsigned char)s[i + size_t(k)];
			if ((d & 0xC0) != 0x80) {
				ok = false;
				break;
			}
			cp = (cp << 6) | (d & 0x3F);
		}
		if (!ok) {
			out += U'\uFFFD';
			++i;
			continue;
		}
		out += cp;
		i += size_t(n) + 1;
	}
	return out;
}

namespace {

class Parser {
public:
	Parser(const std::string &t, std::string *err) : m_t(t), m_err(err) {}

	bool document(Json &out)
	{
		skip();
		if (!value(out, 0))
			return false;
		skip();
		if (m_p != m_t.size())
			return fail("text after the end of the document");
		return true;
	}

private:
	const std::string &m_t;
	std::string *m_err;
	size_t m_p = 0;

	bool fail(const std::string &what)
	{
		if (m_err) {
			int line = 1;
			for (size_t i = 0; i < m_p && i < m_t.size(); ++i)
				line += m_t[i] == '\n';
			*m_err = "JSON line " + std::to_string(line) + ": " + what;
		}
		return false;
	}
	void skip()
	{
		while (m_p < m_t.size() && (m_t[m_p] == ' ' || m_t[m_p] == '\t' || m_t[m_p] == '\n' || m_t[m_p] == '\r'))
			++m_p;
	}
	bool literal(const char *word)
	{
		size_t i = 0;
		while (word[i]) {
			if (m_p + i >= m_t.size() || m_t[m_p + i] != word[i])
				return false;
			++i;
		}
		m_p += i;
		return true;
	}
	bool hex4(unsigned &v)
	{
		if (m_p + 4 > m_t.size())
			return false;
		v = 0;
		for (int i = 0; i < 4; ++i) {
			const char c = m_t[m_p++];
			v <<= 4;
			if (c >= '0' && c <= '9') v |= unsigned(c - '0');
			else if (c >= 'a' && c <= 'f') v |= unsigned(c - 'a' + 10);
			else if (c >= 'A' && c <= 'F') v |= unsigned(c - 'A' + 10);
			else return false;
		}
		return true;
	}
	bool string(std::string &out)
	{
		++m_p;  // the opening quote
		while (m_p < m_t.size()) {
			const char c = m_t[m_p++];
			if (c == '"')
				return true;
			if ((unsigned char)c < 0x20)
				return fail("control character in a string");
			if (c != '\\') {
				out += c;
				continue;
			}
			if (m_p >= m_t.size())
				break;
			const char e = m_t[m_p++];
			switch (e) {
			case '"': out += '"'; break;
			case '\\': out += '\\'; break;
			case '/': out += '/'; break;
			case 'b': out += '\b'; break;
			case 'f': out += '\f'; break;
			case 'n': out += '\n'; break;
			case 'r': out += '\r'; break;
			case 't': out += '\t'; break;
			case 'u': {
				unsigned v = 0;
				if (!hex4(v))
					return fail("bad \\u escape");
				char32_t cp = v;
				if (v >= 0xD800 && v < 0xDC00) {  // a surrogate pair
					unsigned lo = 0;
					if (!literal("\\u") || !hex4(lo) || lo < 0xDC00 || lo >= 0xE000)
						return fail("unpaired surrogate");
					cp = 0x10000 + ((v - 0xD800) << 10) + (lo - 0xDC00);
				} else if (v >= 0xDC00 && v < 0xE000) {
					return fail("unpaired surrogate");
				}
				append_utf8(out, cp);
				break;
			}
			default:
				return fail("bad escape");
			}
		}
		return fail("unterminated string");
	}
	bool value(Json &out, int depth)
	{
		if (depth > 64)
			return fail("nested too deeply");
		if (m_p >= m_t.size())
			return fail("value expected");
		const char c = m_t[m_p];
		if (c == '{') {
			out.type = Json::Object;
			++m_p;
			skip();
			if (m_p < m_t.size() && m_t[m_p] == '}') {
				++m_p;
				return true;
			}
			for (;;) {
				skip();
				if (m_p >= m_t.size() || m_t[m_p] != '"')
					return fail("member name expected");
				std::string key;
				if (!string(key))
					return false;
				skip();
				if (m_p >= m_t.size() || m_t[m_p] != ':')
					return fail("':' expected");
				++m_p;
				skip();
				out.object.emplace_back(std::move(key), Json());
				if (!value(out.object.back().second, depth + 1))
					return false;
				skip();
				if (m_p < m_t.size() && m_t[m_p] == ',') {
					++m_p;
					continue;
				}
				if (m_p < m_t.size() && m_t[m_p] == '}') {
					++m_p;
					return true;
				}
				return fail("',' or '}' expected");
			}
		}
		if (c == '[') {
			out.type = Json::Array;
			++m_p;
			skip();
			if (m_p < m_t.size() && m_t[m_p] == ']') {
				++m_p;
				return true;
			}
			for (;;) {
				skip();
				out.array.emplace_back();
				if (!value(out.array.back(), depth + 1))
					return false;
				skip();
				if (m_p < m_t.size() && m_t[m_p] == ',') {
					++m_p;
					continue;
				}
				if (m_p < m_t.size() && m_t[m_p] == ']') {
					++m_p;
					return true;
				}
				return fail("',' or ']' expected");
			}
		}
		if (c == '"') {
			out.type = Json::String;
			return string(out.string);
		}
		if (literal("true")) {
			out.type = Json::Bool;
			out.boolean = true;
			return true;
		}
		if (literal("false")) {
			out.type = Json::Bool;
			return true;
		}
		if (literal("null")) {
			out.type = Json::Null;
			return true;
		}
		if (c == '-' || (c >= '0' && c <= '9')) {
			const char *start = m_t.c_str() + m_p;
			char *end = nullptr;
			out.type = Json::Number;
			out.number = std::strtod(start, &end);
			if (end == start)
				return fail("bad number");
			m_p += size_t(end - start);
			return true;
		}
		return fail("value expected");
	}
};

} // namespace

bool parse_json(const std::string &text, Json &out, std::string *err)
{
	out = Json();
	return Parser(text, err).document(out);
}

} // namespace cf2::game::l10n
