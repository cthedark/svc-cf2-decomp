// SPDX-License-Identifier: MIT
// Menu layout (menu.h). Evidence for the record format and the cursor cell:
// docs/formats.md (Menu records), docs/notes-game.md (wave 6, menus).
#include "menu.h"

#include <algorithm>
#include <cstdlib>
#include <map>

namespace cf2::game::menu {

int row_start(int y, int cols) { return y == 0 ? 0 : y == 1 ? cols : 2 * cols; }

std::vector<bool> reachable(const Menu &m)
{
	const int n = int(m.items.size());
	std::vector<bool> seen(size_t(n), false);
	if (m.cursor < 0 || m.cursor >= n)
		return seen;
	std::vector<int> todo{ m.cursor };
	seen[size_t(m.cursor)] = true;
	while (!todo.empty()) {
		const Item &it = m.items[size_t(todo.back())];
		todo.pop_back();
		for (int to : { it.up, it.down, it.left, it.right })
			if (to >= 0 && to < n && !seen[size_t(to)]) {
				seen[size_t(to)] = true;
				todo.push_back(to);
			}
	}
	return seen;
}

int room(const Menu &m, int i, int cols)
{
	const Item &it = m.items[size_t(i)];
	int end = cols;
	for (size_t j = 0; j < m.items.size(); ++j) {
		const Item &o = m.items[j];
		if (int(j) != i && o.y == it.y && o.x > it.x)
			end = std::min(end, o.x - 1);  // the next item's cursor cell
	}
	return std::max(0, end - it.x);
}

bool auto_layout(Menu &m, const std::vector<int> &tiles, int cols)
{
	const std::vector<bool> live = reachable(m);
	const size_t n = m.items.size();
	if (std::find(live.begin(), live.end(), true) == live.end())
		return false;
	auto label = [&](size_t i) { return i < tiles.size() ? tiles[i] : 0; };
	// 1 and 2: keep the record's positions when every reachable label fits.
	bool fits = true;
	for (size_t i = 0; i < n; ++i)
		if (live[i] && label(i) > room(m, int(i), cols))
			fits = false;
	for (size_t i = 0; i < n; ++i) {
		Item &it = m.items[i];
		it.width = room(m, int(i), cols);  // (an unreachable item too: up to the next item or the row end)
	}
	if (fits)
		return true;
	// 3: the grid of the reachable items.
	std::vector<int> xs;
	for (size_t i = 0; i < n; ++i)
		if (live[i])
			xs.push_back(m.items[i].x);
	std::sort(xs.begin(), xs.end());
	xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
	const int k = int(xs.size());
	auto column = [&](const Item &it) { return int(std::lower_bound(xs.begin(), xs.end(), it.x) - xs.begin()); };
	std::vector<int> widest(size_t(k), 0);
	for (size_t i = 0; i < n; ++i)
		if (live[i])
			widest[size_t(column(m.items[i]))] = std::max(widest[size_t(column(m.items[i]))], label(i));
	int need = 0;
	for (int w : widest)
		need += 1 + w;
	std::vector<int> cell(static_cast<size_t>(k), 0);  // cursor cell + label tiles of each column
	if (need <= cols) {
		const int spare = cols - need, each = spare / k;
		for (int j = 0; j < k; ++j)
			cell[size_t(j)] = 1 + widest[size_t(j)] + each + (j == k - 1 ? spare - each * k : 0);
	} else {
		std::vector<int> w = widest;
		int total = need;
		while (total > cols) {
			const auto it = std::max_element(w.begin(), w.end());
			if (*it == 0)
				break;  // more columns than the row has tiles: nothing left to cut
			--*it;
			--total;
		}
		for (int j = 0; j < k; ++j)
			cell[size_t(j)] = 1 + w[size_t(j)];
	}
	std::vector<int> start(size_t(k), 0);
	for (int j = 1; j < k; ++j)
		start[size_t(j)] = start[size_t(j - 1)] + cell[size_t(j - 1)];
	for (size_t i = 0; i < n; ++i)
		if (live[i])
			m.items[i].x = start[size_t(column(m.items[i]))] + 1;
	// each label may then use its row up to the next item (an item alone on its
	// row, or in the last column, gets the rest of the row)
	for (size_t i = 0; i < n; ++i)
		if (live[i])
			m.items[i].width = room(m, int(i), cols);
	return true;
}

void derive_links(Menu &m)
{
	const std::vector<bool> live = reachable(m);
	const int n = int(m.items.size());
	std::map<int, std::vector<int>> rows;  // y -> reachable items by x
	for (int i = 0; i < n; ++i)
		if (live[size_t(i)])
			rows[m.items[size_t(i)].y].push_back(i);
	for (auto &[y, v] : rows)
		std::sort(v.begin(), v.end(), [&](int a, int b) { return m.items[size_t(a)].x < m.items[size_t(b)].x; });
	std::vector<int> ys;
	for (const auto &[y, v] : rows)
		ys.push_back(y);
	auto nearest = [&](const std::vector<int> &row, int x) {
		int best = row.front();
		for (int j : row)
			if (std::abs(m.items[size_t(j)].x - x) < std::abs(m.items[size_t(best)].x - x))
				best = j;
		return best;
	};
	std::vector<Item> out = m.items;
	for (size_t r = 0; r < ys.size(); ++r) {
		const std::vector<int> &row = rows[ys[r]];
		const std::vector<int> &above = rows[ys[(r + ys.size() - 1) % ys.size()]];
		const std::vector<int> &below = rows[ys[(r + 1) % ys.size()]];
		for (size_t c = 0; c < row.size(); ++c) {
			Item &it = out[size_t(row[c])];
			it.left = row[(c + row.size() - 1) % row.size()];
			it.right = row[(c + 1) % row.size()];
			it.up = nearest(above, it.x);
			it.down = nearest(below, it.x);
		}
	}
	m.items = out;
}

bool check(const Menu &m, std::string *err, int cols)
{
	auto fail = [&](const std::string &s) {
		if (err)
			*err = s;
		return false;
	};
	const std::vector<bool> live = reachable(m);
	const int n = int(m.items.size());
	for (int i = 0; i < n; ++i) {
		const Item &it = m.items[size_t(i)];
		for (int to : { it.up, it.down, it.left, it.right })
			if (live[size_t(i)] && (to < 0 || to >= n))
				return fail("item " + std::to_string(i) + " links to item " + std::to_string(to) + ", which the menu does not have");
		if (it.y < 0 || it.y >= kRows)
			return fail("item " + std::to_string(i) + ": y must be 0-2");
		if (live[size_t(i)] && it.x < 1)
			return fail("item " + std::to_string(i) + ": x must be at least 1 (the cursor is drawn at x - 1)");
		if (it.x + it.width > cols)
			return fail("item " + std::to_string(i) + " runs past the end of its row (" + std::to_string(cols) + " tiles)");
	}
	for (int i = 0; i < n; ++i)
		for (int j = i + 1; j < n; ++j) {
			const Item &a = m.items[size_t(i)], &b = m.items[size_t(j)];
			if (a.y != b.y)
				continue;
			const int a0 = a.x - (live[size_t(i)] ? 1 : 0), a1 = a.x + a.width;
			const int b0 = b.x - (live[size_t(j)] ? 1 : 0), b1 = b.x + b.width;
			if (a0 < b1 && b0 < a1)
				return fail("items " + std::to_string(i) + " and " + std::to_string(j) + " overlap on row " + std::to_string(a.y));
		}
	return true;
}

bool apply(Menu &m, const Override &o, const std::vector<int> &tiles, std::string *err, int cols)
{
	Menu t = m;
	if (o.items.size() > t.items.size()) {
		if (err)
			*err = "gives " + std::to_string(o.items.size()) + " items, the menu has " + std::to_string(t.items.size());
		return false;
	}
	for (size_t i = 0; i < o.items.size(); ++i) {
		const ItemOverride &v = o.items[i];
		Item &it = t.items[i];
		auto take = [](int &dst, int src) {
			if (src >= 0)
				dst = src;
		};
		take(it.x, v.x);
		take(it.y, v.y);
		take(it.up, v.up);
		take(it.down, v.down);
		take(it.left, v.left);
		take(it.right, v.right);
	}
	if (o.links_auto)
		derive_links(t);
	if (o.automatic) {
		auto_layout(t, tiles, cols);
	} else {
		for (size_t i = 0; i < t.items.size(); ++i) {
			Item &it = t.items[i];
			const int given = i < o.items.size() ? o.items[i].width : -1;
			it.width = given >= 0 ? given : room(t, int(i), cols);
		}
	}
	if (!check(t, err, cols))
		return false;
	m = t;
	return true;
}

} // namespace cf2::game::menu
