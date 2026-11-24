// SPDX-License-Identifier: MIT
// cf2 app input: keyboard and gamepad bindings (SDL3), gamepad hot-plug. The game
// sees the pad once per emulated frame (pad_bits() right before run_frame), as on
// the console, so input never changes the game's timing.
#pragma once

#include "config.h"

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>
#include <vector>

namespace cf2app {

class Input {
public:
	~Input();
	// Resolves the binding names; unknown names are returned as warnings.
	std::vector<std::string> set_bindings(const Config &c);
	// Gamepad hot-plug (SDL_EVENT_GAMEPAD_ADDED / REMOVED). Returns a status line, or "".
	std::string handle_event(const SDL_Event &ev);
	void open_present_gamepads();

	uint8_t pad_bits() const;     // ngpc::PAD_* bits from every keyboard key and gamepad
	bool held(Button b) const;
	// Buttons a key-down or gamepad-button-down event presses (none for others).
	std::vector<Button> pressed(const SDL_Event &ev) const;
	size_t gamepads() const { return m_pads.size(); }
	std::string gamepad_names() const;

	static std::string key_name(SDL_Scancode s);
	static std::string pad_button_name(SDL_GamepadButton b);

private:
	std::vector<SDL_Scancode> m_keys[int(Button::Count)];
	std::vector<SDL_GamepadButton> m_buttons[int(Button::Count)];
	std::vector<SDL_Gamepad *> m_pads;
};

} // namespace cf2app
