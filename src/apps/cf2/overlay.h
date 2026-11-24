// SPDX-License-Identifier: MIT
// cf2 app overlay: our own menu and messages drawn over the game picture (SDL's
// built-in 8x8 debug font, ASCII only). The game is paused while the menu is open.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace cf2app {

struct MenuItem {
	std::string label, value;
	std::function<void(int)> change;  // left/right (-1/+1); also Enter (+1) when there is no activate
	std::function<void()> activate;   // Enter / A
	bool header = false;              // a heading line, not selectable

	MenuItem(std::string l, std::string v, std::function<void(int)> c, std::function<void()> a = nullptr, bool h = false)
	    : label(std::move(l)), value(std::move(v)), change(std::move(c)), activate(std::move(a)), header(h)
	{
	}
};

class Overlay {
public:
	enum class Nav { Up, Down, Left, Right, Accept, Back };

	bool open = false;
	std::string title, footer;
	std::vector<MenuItem> items;
	int selected = 0;
	std::string prompt;  // shown instead of the menu while a binding waits for a key

	void show_message(const std::string &msg, uint64_t now_ns, uint64_t duration_ns = 3000000000ull);
	void nav(Nav n);  // Back is handled by the caller (close or go up a page)
	void fix_selection();
	// Draws over whatever is in the render target (window coordinates).
	void draw(SDL_Renderer *ren, uint64_t now_ns);

private:
	struct Message {
		std::string text;
		uint64_t until;
	};
	std::vector<Message> m_messages;
};

} // namespace cf2app
