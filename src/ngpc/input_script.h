// SPDX-License-Identifier: MIT
// Input scripts: one "FRAME BUTTONS" line per change; buttons hold until the next line.
//   # comment
//   0    -          (nothing pressed)
//   300  A          (A from frame 300)
//   310  -
//   400  up+B       (several buttons joined with '+' or ',')
// Button names: U/up, D/down, L/left, R/right, A, B, O/option (case-insensitive).
#pragma once

#include <cstdint>
#include <map>
#include <string>

namespace ngpc {

class InputScript {
public:
	bool load(const std::string &path, std::string *err);
	bool parse(const std::string &text, std::string *err);
	uint8_t buttons_at(uint64_t frame) const;
	bool empty() const { return m_events.empty(); }

private:
	std::map<uint64_t, uint8_t> m_events;
};

} // namespace ngpc
