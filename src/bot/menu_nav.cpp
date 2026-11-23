// SPDX-License-Identifier: MIT
#include "menu_nav.h"

#include <deque>

namespace cf2bot {

namespace {
constexpr uint8_t kNavPad[4] = { 0x01, 0x02, 0x04, 0x08 };  // up, down, left, right
}

std::vector<MenuItem> read_menu_items(const Memory &mem, uint32_t at, int max_items)
{
	std::vector<MenuItem> items;
	if (at < 0x200000 || at >= 0x400000)
		return items;
	for (int k = 0; k < max_items; ++k) {
		if (mem.u8(at) == 0x00)
			break;
		MenuItem it;
		it.x = mem.u8(at);
		it.y = mem.u8(at + 1);
		for (int d = 0; d < 4; ++d)
			it.nav[d] = mem.u8(at + 2 + uint32_t(d));
		at += 6;
		// Label up to the 0B line break; 01-07 xx are two-byte glyphs.
		int guard = 0;
		while (mem.u8(at) != 0x0B && mem.u8(at) != 0x00 && guard++ < 64)
			at += (mem.u8(at) >= 0x01 && mem.u8(at) <= 0x07) ? 2 : 1;
		if (mem.u8(at) != 0x0B)
			break;
		++at;
		items.push_back(it);
	}
	for (auto &it : items)
		for (int &n : it.nav)
			if (n < 0 || n >= int(items.size()))
				n = -1;
	return items;
}

std::vector<MenuItem> read_menu_record(const Memory &mem, uint32_t at, int count)
{
	std::vector<MenuItem> items;
	if (at < 0x200000 || at >= 0x400000 || count <= 0 || count > 16)
		return items;
	for (int k = 0; k < count; ++k) {
		MenuItem it;
		it.x = mem.u8(at);
		it.y = mem.u8(at + 1);
		for (int d = 0; d < 4; ++d)
			it.nav[d] = mem.u8(at + 2 + uint32_t(d));
		at += 6;
		int guard = 0;
		while (mem.u8(at) != 0x0B && mem.u8(at) != 0x00 && guard++ < 64)
			at += (mem.u8(at) >= 0x01 && mem.u8(at) <= 0x07) ? 2 : 1;
		if (mem.u8(at) != 0x0B)
			return {};
		++at;
		items.push_back(it);
	}
	for (auto &it : items)
		for (int &n : it.nav)
			if (n < 0 || n >= int(items.size()))
				n = -1;
	return items;
}

uint8_t menu_step(const std::vector<MenuItem> &items, int from, int to)
{
	const int n = int(items.size());
	if (from == to || from < 0 || to < 0 || from >= n || to >= n)
		return 0;
	// Breadth-first from `from`, remembering the first move of each path.
	std::vector<int> first(size_t(n), -1);
	std::vector<bool> seen(size_t(n), false);
	std::deque<int> q;
	seen[size_t(from)] = true;
	q.push_back(from);
	while (!q.empty()) {
		const int cur = q.front();
		q.pop_front();
		for (int d = 0; d < 4; ++d) {
			const int nx = items[size_t(cur)].nav[d];
			if (nx < 0 || seen[size_t(nx)])
				continue;
			seen[size_t(nx)] = true;
			first[size_t(nx)] = (cur == from) ? d : first[size_t(cur)];
			if (nx == to)
				return kNavPad[first[size_t(nx)]];
			q.push_back(nx);
		}
	}
	return 0;
}

uint8_t ring_step(int from, int to, int n, uint8_t fwd, uint8_t back)
{
	if (from == to || n <= 0)
		return 0;
	const int ahead = ((to - from) % n + n) % n;
	return ahead <= n - ahead ? fwd : back;
}

} // namespace cf2bot
