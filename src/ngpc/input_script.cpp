// SPDX-License-Identifier: MIT
#include "input_script.h"

#include "machine.h"

#include <cctype>
#include <fstream>
#include <sstream>

namespace ngpc {

namespace {
bool button_bit(std::string name, uint8_t *bit)
{
	for (auto &c : name)
		c = char(std::tolower(static_cast<unsigned char>(c)));
	if (name == "u" || name == "up") *bit = PAD_UP;
	else if (name == "d" || name == "down") *bit = PAD_DOWN;
	else if (name == "l" || name == "left") *bit = PAD_LEFT;
	else if (name == "r" || name == "right") *bit = PAD_RIGHT;
	else if (name == "a") *bit = PAD_A;
	else if (name == "b") *bit = PAD_B;
	else if (name == "o" || name == "option" || name == "opt") *bit = PAD_OPTION;
	else return false;
	return true;
}
} // namespace

bool InputScript::load(const std::string &path, std::string *err)
{
	std::ifstream f(path);
	if (!f) {
		if (err)
			*err = "cannot open input script " + path;
		return false;
	}
	std::stringstream ss;
	ss << f.rdbuf();
	return parse(ss.str(), err);
}

bool InputScript::parse(const std::string &text, std::string *err)
{
	std::istringstream in(text);
	std::string line;
	int lineno = 0;
	while (std::getline(in, line)) {
		++lineno;
		if (auto hash = line.find('#'); hash != std::string::npos)
			line.resize(hash);
		std::istringstream ls(line);
		std::string frame_s, buttons;
		if (!(ls >> frame_s))
			continue;
		ls >> buttons;
		char *end = nullptr;
		const unsigned long long frame = std::strtoull(frame_s.c_str(), &end, 10);
		if (!end || *end) {
			if (err)
				*err = "line " + std::to_string(lineno) + ": bad frame number '" + frame_s + "'";
			return false;
		}
		uint8_t bits = 0;
		if (!buttons.empty() && buttons != "-") {
			std::string tok;
			for (size_t i = 0; i <= buttons.size(); ++i) {
				if (i == buttons.size() || buttons[i] == '+' || buttons[i] == ',') {
					uint8_t b = 0;
					if (!button_bit(tok, &b)) {
						if (err)
							*err = "line " + std::to_string(lineno) + ": unknown button '" + tok + "'";
						return false;
					}
					bits |= b;
					tok.clear();
				} else {
					tok += buttons[i];
				}
			}
		}
		m_events[frame] = bits;
	}
	return true;
}

uint8_t InputScript::buttons_at(uint64_t frame) const
{
	auto it = m_events.upper_bound(frame);
	if (it == m_events.begin())
		return 0;
	return std::prev(it)->second;
}

} // namespace ngpc
