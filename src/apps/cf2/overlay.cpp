// SPDX-License-Identifier: MIT
#include "overlay.h"

#include <algorithm>
#include <cmath>

namespace cf2app {

namespace {

constexpr int kCols = 48, kRows = 24;  // the menu's text grid; scaled up to fit the window
constexpr float kChar = float(SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE);

std::string ascii(const std::string &s)
{
	std::string out;
	for (unsigned char c : s)
		out += (c >= 0x20 && c < 0x7f) ? char(c) : '?';
	return out;
}

} // namespace

void Overlay::show_message(const std::string &msg, uint64_t now_ns, uint64_t duration_ns)
{
	m_messages.push_back({ msg, now_ns + duration_ns });
	if (m_messages.size() > 4)
		m_messages.erase(m_messages.begin());
}

void Overlay::fix_selection()
{
	if (items.empty()) {
		selected = 0;
		return;
	}
	selected = std::clamp(selected, 0, int(items.size()) - 1);
	for (int step = 0; step < int(items.size()) && items[size_t(selected)].header; ++step)
		selected = (selected + 1) % int(items.size());
}

void Overlay::nav(Nav n)
{
	if (items.empty())
		return;
	const int count = int(items.size());
	if (n == Nav::Up || n == Nav::Down) {
		const int d = n == Nav::Up ? -1 : 1;
		for (int step = 0; step < count; ++step) {
			selected = (selected + d + count) % count;
			if (!items[size_t(selected)].header)
				break;
		}
		return;
	}
	MenuItem &it = items[size_t(selected)];
	if ((n == Nav::Left || n == Nav::Right) && it.change)
		it.change(n == Nav::Left ? -1 : 1);
	else if (n == Nav::Accept) {
		if (it.activate)
			it.activate();
		else if (it.change)
			it.change(1);
	}
}

void Overlay::draw(SDL_Renderer *ren, uint64_t now_ns)
{
	m_messages.erase(std::remove_if(m_messages.begin(), m_messages.end(), [&](const Message &m) { return m.until <= now_ns; }),
	                 m_messages.end());
	if (!open && m_messages.empty())
		return;
	int w = 0, h = 0;
	SDL_GetCurrentRenderOutputSize(ren, &w, &h);
	float sx = 1, sy = 1;
	SDL_GetRenderScale(ren, &sx, &sy);
	const float s = std::max(1.0f, std::floor(std::min(float(w) / (kCols * kChar), float(h) / (kRows * kChar))));
	SDL_SetRenderScale(ren, s, s);
	SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
	const float W = float(w) / s, H = float(h) / s;
	if (open) {
		SDL_SetRenderDrawColor(ren, 0, 0, 0, 210);
		SDL_FRect all{ 0, 0, W, H };
		SDL_RenderFillRect(ren, &all);
		const float x0 = std::max(2.0f, (W - kCols * kChar) / 2), lh = kChar + 2;
		float y = 4;
		SDL_SetRenderDrawColor(ren, 255, 220, 120, 255);
		SDL_RenderDebugText(ren, x0, y, ascii(title).c_str());
		y += lh * 1.5f;
		if (!prompt.empty()) {
			SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
			SDL_RenderDebugText(ren, x0, y, ascii(prompt).c_str());
		} else {
			// scroll so the selection stays visible
			const int visible = std::max(1, int((H - y - lh * 2) / lh));
			int first = std::clamp(selected - visible / 2, 0, std::max(0, int(items.size()) - visible));
			for (int i = first; i < int(items.size()) && i < first + visible; ++i) {
				const MenuItem &it = items[size_t(i)];
				if (i == selected) {
					SDL_SetRenderDrawColor(ren, 60, 90, 170, 255);
					SDL_FRect r{ x0 - 2, y - 1, kCols * kChar + 4, lh };
					SDL_RenderFillRect(ren, &r);
				}
				if (it.header)
					SDL_SetRenderDrawColor(ren, 150, 200, 255, 255);
				else
					SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
				std::string label = ascii(it.label);
				SDL_RenderDebugText(ren, x0 + (it.header ? 0 : kChar), y, label.c_str());
				if (!it.value.empty()) {
					std::string v = ascii(it.value);
					const int room = kCols - 27;
					if (int(v.size()) > room)
						v = v.substr(0, size_t(room - 2)) + "..";
					if (it.change)
						v = "< " + v + " >";
					SDL_RenderDebugText(ren, x0 + 25 * kChar, y, v.c_str());
				}
				y += lh;
			}
		}
		if (!footer.empty()) {
			SDL_SetRenderDrawColor(ren, 180, 180, 180, 255);
			SDL_RenderDebugText(ren, x0, H - lh - 2, ascii(footer).c_str());
		}
	}
	// messages: bottom left, over the picture; a long one wraps at the window's edge
	// (at a space when there is one)
	const size_t cols = size_t(std::max(10.0f, (W - 6) / kChar));
	std::vector<std::string> lines;
	for (const Message &m : m_messages) {
		std::string t = ascii(m.text);
		while (t.size() > cols) {
			size_t cut = t.rfind(' ', cols);
			if (cut == std::string::npos || cut < cols / 2)
				cut = cols;
			lines.push_back(t.substr(0, cut));
			t = t.substr(cut < t.size() && t[cut] == ' ' ? cut + 1 : cut);
		}
		lines.push_back(t);
	}
	float y = H - (kChar + 4) * float(lines.size()) - (open ? kChar * 2 + 6 : 2);
	for (const std::string &t : lines) {
		SDL_SetRenderDrawColor(ren, 0, 0, 0, 180);
		SDL_FRect r{ 0, y - 2, float(t.size()) * kChar + 6, kChar + 4 };
		SDL_RenderFillRect(ren, &r);
		SDL_SetRenderDrawColor(ren, 255, 255, 160, 255);
		SDL_RenderDebugText(ren, 3, y, t.c_str());
		y += kChar + 4;
	}
	SDL_SetRenderScale(ren, sx, sy);
}

} // namespace cf2app
