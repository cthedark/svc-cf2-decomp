// SPDX-License-Identifier: MIT
#include "coverage.h"

#include <cstdio>

namespace ngpc {

Coverage::Kind Coverage::classify(const std::string &text)
{
	size_t sp = text.find(' ');
	const std::string mn = text.substr(0, sp);
	std::string ops = sp == std::string::npos ? std::string() : text.substr(sp + 1);
	while (!ops.empty() && ops.back() == ' ')
		ops.pop_back();
	const size_t comma = ops.rfind(',');
	const std::string last = comma == std::string::npos ? ops : ops.substr(comma + 1);
	const bool direct = last.rfind("0x", 0) == 0 || (!last.empty() && last[0] >= '0' && last[0] <= '9');
	if (mn == "call")
		return direct ? K_CALL : K_CALL_X;
	if (mn == "calr")
		return K_CALL;
	if (mn == "jp")
		return direct ? K_JUMP : K_JUMP_X;
	if (mn == "jr" || mn == "jrl" || mn == "djnz")
		return K_JUMP;
	if (mn == "ret" || mn == "retd")
		return K_RET;
	if (mn == "reti")
		return K_RETI;
	if (mn == "swi")
		return K_SWI;
	return K_OTHER;
}

Coverage::Decoded Coverage::decode(uint32_t pc)
{
	if (pc < 0x200000)  // RAM: code there can change, so decode every time
		return m_decode(pc);
	auto it = m_cache.find(pc);
	if (it != m_cache.end())
		return it->second;
	const Decoded d = m_decode(pc);
	m_cache.emplace(pc, d);
	return d;
}

void Coverage::add_target(uint32_t pc, uint8_t kind, uint32_t from, uint64_t frame)
{
	auto [it, fresh] = m_targets.try_emplace(pc);
	Target &t = it->second;
	if (fresh) {
		t.first_frame = frame;
		t.first_from = from;
	}
	t.kinds |= kind;
	++t.count;
}

void Coverage::transfer(const Ctx &from, uint32_t pc, uint32_t sp, uint64_t frame)
{
	switch (from.d.kind) {
	case K_CALL:
	case K_CALL_X:
		add_target(pc, from.d.kind == K_CALL ? T_CALL : T_CALL_X, from.pc, frame);
		m_frames.push_back(Frame{ pc, sp });
		break;
	case K_JUMP:
	case K_JUMP_X:
		add_target(pc, from.d.kind == K_JUMP ? T_JUMP : T_JUMP_X, from.pc, frame);
		break;
	case K_RET:
	case K_RETI:
		break;
	default:
		if (from.pc >= vector_lo && from.pc < vector_hi) {
			add_target(pc, T_VECTOR, from.pc, frame);
			m_frames.push_back(Frame{ pc, sp });
		} else if (from.pc < 0xff0000) {
			++m_unexplained;
			++m_unexplained_pairs[{ from.pc, pc }];
		}
		break;
	}
}

void Coverage::step(uint32_t pc, uint32_t sp, uint64_t frame)
{
	pc &= 0xffffff;
	while (!m_frames.empty() && sp > m_frames.back().sp)
		m_frames.pop_back();

	if (m_have_prev) {
		const uint32_t fall = (m_prev.pc + m_prev.d.len) & 0xffffff;
		const bool entry = pc >= entry_lo && pc < entry_hi && pc != fall && m_prev.d.kind != K_RETI;
		if (entry) {
			m_irq.push_back(m_prev);  // interrupt or SWI: resolve the interrupted instruction at RETI
		} else if (m_prev.d.kind == K_RETI && !m_irq.empty()) {
			const Ctx ctx = m_irq.back();
			m_irq.pop_back();
			if (pc != ((ctx.pc + ctx.d.len) & 0xffffff))
				transfer(ctx, pc, sp, frame);
		} else if (pc != fall && !(pc == m_prev.pc && m_prev.d.kind == K_OTHER)) {
			// (a block instruction such as ldir runs again at the same pc each iteration)
			transfer(m_prev, pc, sp, frame);
		}
	}

	const Decoded d = decode(pc);
	auto [it, fresh] = m_insns.try_emplace(pc);
	if (fresh) {
		it->second.owner = m_frames.empty() ? root : m_frames.back().owner;
		it->second.len = d.len;
		it->second.first_frame = frame;
	}
	m_prev = Ctx{ pc, d };
	m_have_prev = true;
}

bool Coverage::write(const std::string &path, const std::string &header) const
{
	std::FILE *f = std::fopen(path.c_str(), "w");
	if (!f)
		return false;
	std::fprintf(f, "# cvs-cf2-decomp coverage v1\n");
	if (!header.empty())
		std::fprintf(f, "# %s\n", header.c_str());
	std::fprintf(f, "# I addr len owner first_frame      executed instruction start; owner = function it ran in\n");
	std::fprintf(f, "# T addr kinds first_frame count from  control-transfer target; kinds: c call, C computed call,\n");
	std::fprintf(f, "#                                      j jump, J computed jump, v interrupt handler\n");
	std::fprintf(f, "# unexplained transfers: %llu\n", static_cast<unsigned long long>(m_unexplained));
	for (auto &[p, n] : m_unexplained_pairs)
		std::fprintf(f, "# U %06X -> %06X x%llu\n", p.first, p.second, static_cast<unsigned long long>(n));
	for (auto &[a, i] : m_insns)
		std::fprintf(f, "I %06X %u %06X %llu\n", a, i.len, i.owner, static_cast<unsigned long long>(i.first_frame));
	for (auto &[a, t] : m_targets) {
		std::string k;
		if (t.kinds & T_CALL) k += 'c';
		if (t.kinds & T_CALL_X) k += 'C';
		if (t.kinds & T_JUMP) k += 'j';
		if (t.kinds & T_JUMP_X) k += 'J';
		if (t.kinds & T_VECTOR) k += 'v';
		std::fprintf(f, "T %06X %s %llu %llu %06X\n", a, k.c_str(), static_cast<unsigned long long>(t.first_frame),
		             static_cast<unsigned long long>(t.count), t.first_from);
	}
	return std::fclose(f) == 0;
}

} // namespace ngpc
