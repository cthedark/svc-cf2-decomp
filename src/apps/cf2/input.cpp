// SPDX-License-Identifier: MIT
#include "input.h"

#include "ngpc/machine.h"

#include <algorithm>

namespace cf2app {

namespace {

constexpr int16_t kStickDeadZone = 16000;  // of 32767: half-way, so a resting stick never moves the cursor

} // namespace

Input::~Input()
{
	for (SDL_Gamepad *g : m_pads)
		SDL_CloseGamepad(g);
}

std::vector<std::string> Input::set_bindings(const Config &c)
{
	std::vector<std::string> warnings;
	for (int i = 0; i < int(Button::Count); ++i) {
		m_keys[i].clear();
		m_buttons[i].clear();
		auto k = c.keys.find(Button(i));
		if (k != c.keys.end())
			for (const std::string &n : k->second) {
				const SDL_Scancode s = SDL_GetScancodeFromName(n.c_str());
				if (s == SDL_SCANCODE_UNKNOWN)
					warnings.push_back(std::string("key.") + button_id(Button(i)) + ": unknown key '" + n + "'");
				else
					m_keys[i].push_back(s);
			}
		auto p = c.pad.find(Button(i));
		if (p != c.pad.end())
			for (const std::string &n : p->second) {
				const SDL_GamepadButton b = SDL_GetGamepadButtonFromString(n.c_str());
				if (b == SDL_GAMEPAD_BUTTON_INVALID)
					warnings.push_back(std::string("pad.") + button_id(Button(i)) + ": unknown gamepad button '" + n + "'");
				else
					m_buttons[i].push_back(b);
			}
	}
	return warnings;
}

void Input::open_present_gamepads()
{
	int n = 0;
	SDL_JoystickID *ids = SDL_GetGamepads(&n);
	for (int i = 0; ids && i < n; ++i) {
		SDL_Event ev{};
		ev.type = SDL_EVENT_GAMEPAD_ADDED;
		ev.gdevice.which = ids[i];
		handle_event(ev);
	}
	SDL_free(ids);
}

std::string Input::handle_event(const SDL_Event &ev)
{
	if (ev.type == SDL_EVENT_GAMEPAD_ADDED) {
		for (SDL_Gamepad *g : m_pads)
			if (SDL_GetGamepadID(g) == ev.gdevice.which)
				return "";
		SDL_Gamepad *g = SDL_OpenGamepad(ev.gdevice.which);
		if (!g)
			return std::string("gamepad: ") + SDL_GetError();
		m_pads.push_back(g);
		const char *n = SDL_GetGamepadName(g);
		return std::string("gamepad connected: ") + (n ? n : "?");
	}
	if (ev.type == SDL_EVENT_GAMEPAD_REMOVED) {
		for (size_t i = 0; i < m_pads.size(); ++i)
			if (SDL_GetGamepadID(m_pads[i]) == ev.gdevice.which) {
				const char *n = SDL_GetGamepadName(m_pads[i]);
				std::string msg = std::string("gamepad disconnected: ") + (n ? n : "?");
				SDL_CloseGamepad(m_pads[i]);
				m_pads.erase(m_pads.begin() + long(i));
				return msg;
			}
	}
	return "";
}

bool Input::held(Button b) const
{
	const bool *k = SDL_GetKeyboardState(nullptr);
	for (SDL_Scancode s : m_keys[int(b)])
		if (k[s])
			return true;
	for (SDL_Gamepad *g : m_pads) {
		for (SDL_GamepadButton gb : m_buttons[int(b)])
			if (SDL_GetGamepadButton(g, gb))
				return true;
		// the left stick moves the d-pad too
		const int16_t x = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY);
		if ((b == Button::Left && x < -kStickDeadZone) || (b == Button::Right && x > kStickDeadZone) ||
		    (b == Button::Up && y < -kStickDeadZone) || (b == Button::Down && y > kStickDeadZone))
			return true;
	}
	return false;
}

uint8_t Input::pad_bits() const
{
	uint8_t pad = 0;
	if (held(Button::Up)) pad |= ngpc::PAD_UP;
	if (held(Button::Down)) pad |= ngpc::PAD_DOWN;
	if (held(Button::Left)) pad |= ngpc::PAD_LEFT;
	if (held(Button::Right)) pad |= ngpc::PAD_RIGHT;
	if (held(Button::A)) pad |= ngpc::PAD_A;
	if (held(Button::B)) pad |= ngpc::PAD_B;
	if (held(Button::Option)) pad |= ngpc::PAD_OPTION;
	// both directions of an axis at once never happen on the console's d-pad
	if ((pad & (ngpc::PAD_UP | ngpc::PAD_DOWN)) == (ngpc::PAD_UP | ngpc::PAD_DOWN))
		pad &= uint8_t(~(ngpc::PAD_UP | ngpc::PAD_DOWN));
	if ((pad & (ngpc::PAD_LEFT | ngpc::PAD_RIGHT)) == (ngpc::PAD_LEFT | ngpc::PAD_RIGHT))
		pad &= uint8_t(~(ngpc::PAD_LEFT | ngpc::PAD_RIGHT));
	return pad;
}

std::vector<Button> Input::pressed(const SDL_Event &ev) const
{
	std::vector<Button> out;
	for (int i = 0; i < int(Button::Count); ++i) {
		if (ev.type == SDL_EVENT_KEY_DOWN &&
		    std::find(m_keys[i].begin(), m_keys[i].end(), ev.key.scancode) != m_keys[i].end())
			out.push_back(Button(i));
		if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
		    std::find(m_buttons[i].begin(), m_buttons[i].end(), SDL_GamepadButton(ev.gbutton.button)) != m_buttons[i].end())
			out.push_back(Button(i));
	}
	return out;
}

std::string Input::gamepad_names() const
{
	std::string s;
	for (SDL_Gamepad *g : m_pads) {
		const char *n = SDL_GetGamepadName(g);
		s += (s.empty() ? "" : ", ") + std::string(n ? n : "?");
	}
	return s.empty() ? "none" : s;
}

std::string Input::key_name(SDL_Scancode s)
{
	const char *n = SDL_GetScancodeName(s);
	return n ? n : "";
}

std::string Input::pad_button_name(SDL_GamepadButton b)
{
	const char *n = SDL_GetGamepadStringForButton(b);
	return n ? n : "";
}

} // namespace cf2app
