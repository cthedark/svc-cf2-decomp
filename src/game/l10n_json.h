// SPDX-License-Identifier: MIT
// A small JSON reader for language files (docs/l10n.md). Strings are kept as
// UTF-8; numbers as double. Enough for the language file format, not a
// general-purpose library.
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace cf2::game::l10n {

struct JsonMember;

struct Json {
	enum Type { Null, Bool, Number, String, Array, Object };
	Type type = Null;
	bool boolean = false;
	double number = 0;
	std::string string;
	std::vector<Json> array;
	std::vector<JsonMember> object;  // in file order

	// The member `key` of an object, or nullptr.
	const Json *get(const std::string &key) const;
	// The member's string, or `fallback` when it is missing or not a string.
	std::string get_string(const std::string &key, const std::string &fallback = "") const;
};

// One member of an object. Not std::pair<std::string, Json>: a pair of the still
// incomplete Json inside Json itself is undefined, and clang with libstdc++ rejects
// it. Named like a pair so `.first`, `.second` and `auto &[key, value]` still work.
struct JsonMember {
	std::string first;
	Json second;
};

// Parses `text`. On error returns false with a message naming the line.
bool parse_json(const std::string &text, Json &out, std::string *err);

// Appends the UTF-8 encoding of `cp` to `out`.
void append_utf8(std::string &out, char32_t cp);
// Decodes UTF-8; invalid sequences become U+FFFD.
std::u32string utf8_to_u32(const std::string &s);

} // namespace cf2::game::l10n
