// SPDX-License-Identifier: MIT
#include "town.h"

#include <cstdlib>
#include <deque>

namespace cf2bot {

bool story_flag(const Memory &mem, int flag)
{
	flag &= 0x7FFF;
	return (mem.u8(ram::kStoryFlags + uint32_t(flag >> 3)) >> (flag & 7)) & 1;
}

std::vector<Place> read_places(const Memory &mem)
{
	std::vector<Place> out;
	const int map = mem.u8(ram::kMapId) - 0x10;
	if (map < 0 || map > 15)
		return out;
	const uint32_t table = mem.u32(ram::kPlaceTable);
	uint32_t at = mem.u32(table + 4 * uint32_t(map));
	if (at < 0x200000 || at >= 0x400000)
		return out;
	// Entries: u16 x, u16 y, u8 w, u8 h, u8 place, u8 pad; 0xFFFF ends.
	for (int k = 0; k < 32 && mem.u16(at) != 0xFFFF; ++k, at += 8) {
		Place p;
		p.x0 = mem.u16(at);
		p.y0 = mem.u16(at + 2);
		p.x1 = p.x0 + mem.u8(at + 4);
		p.y1 = p.y0 + mem.u8(at + 5);
		p.id = mem.u8(at + 6);
		p.open = story_flag(mem, 0xC8 + p.id);
		out.push_back(p);
	}
	return out;
}

int TownWalker::index_of(const Node &n)
{
	auto it = m_index.find(n);
	if (it != m_index.end())
		return it->second;
	const int i = int(m_nodes.size());
	m_nodes.push_back(n);
	m_index[n] = i;
	return i;
}

std::array<int, 4> &TownWalker::edges_of(const Node &n)
{
	index_of(n);
	auto it = m_edges.find(n);
	if (it == m_edges.end())
		it = m_edges.emplace(n, std::array<int, 4>{ kUnknown, kUnknown, kUnknown, kUnknown }).first;
	return it->second;
}

int TownWalker::next(int x, int y, const Place &target)
{
	const Node cur{ x, y };
	if (m_pending >= 0) {
		auto &e = edges_of(m_from);
		e[size_t(m_pending)] = (cur == m_from) ? kBlocked : index_of(cur);
		m_pending = -1;
	}
	edges_of(cur);
	if (target.contains(x, y))
		return -1;

	// Breadth-first over the known roads from here.
	const int start = index_of(cur);
	std::vector<int> first(m_nodes.size(), -1), dist(m_nodes.size(), -1);
	std::deque<int> q;
	dist[size_t(start)] = 0;
	q.push_back(start);
	const int tx = (target.x0 + target.x1) / 2, ty = (target.y0 + target.y1) / 2;
	int best_frontier = -1, best_score = 1 << 30, best_dir = -1;
	while (!q.empty()) {
		const int n = q.front();
		q.pop_front();
		const Node node = m_nodes[size_t(n)];
		if (target.contains(node.first, node.second)) {
			m_from = cur;
			m_pending = first[size_t(n)];
			return m_pending;
		}
		const auto &e = edges_of(node);
		for (int d = 0; d < 4; ++d) {
			if (e[size_t(d)] == kUnknown) {
				// Untried road: score by the walk to it plus the distance left,
				// with a small preference for directions that point at the target.
				const int dx = tx - node.first, dy = ty - node.second;
				const int toward = (d == 0 && dy < 0) || (d == 1 && dy > 0) || (d == 2 && dx < 0) || (d == 3 && dx > 0);
				const int score = dist[size_t(n)] * 8 + std::abs(dx) + std::abs(dy) - (toward ? 6 : 0);
				if (score < best_score) {
					best_score = score;
					best_frontier = n;
					best_dir = d;
				}
				continue;
			}
			const int nx = e[size_t(d)];
			if (nx < 0 || dist[size_t(nx)] >= 0)
				continue;
			if (size_t(nx) >= dist.size()) {
				dist.resize(m_nodes.size(), -1);
				first.resize(m_nodes.size(), -1);
			}
			dist[size_t(nx)] = dist[size_t(n)] + 1;
			first[size_t(nx)] = (n == start) ? d : first[size_t(n)];
			q.push_back(nx);
		}
	}
	if (best_frontier < 0)
		return -1;
	m_from = cur;
	m_pending = (best_frontier == start) ? best_dir : first[size_t(best_frontier)];
	return m_pending;
}

} // namespace cf2bot
