// SPDX-License-Identifier: MIT
#include "flash.h"

#include <cstdio>
#include <cstring>

namespace ngpc {

namespace {
bool is_addr(uint32_t off, uint32_t a) { return (off & 0x7fff) == a; }

void put32(std::FILE *f, uint32_t v)
{
	uint8_t b[4] = { uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24) };
	std::fwrite(b, 1, 4, f);
}

bool get32(std::FILE *f, uint32_t *v)
{
	uint8_t b[4];
	if (std::fread(b, 1, 4, f) != 4)
		return false;
	*v = b[0] | (b[1] << 8) | (b[2] << 16) | (uint32_t(b[3]) << 24);
	return true;
}
} // namespace

void FlashChip::attach(std::vector<uint8_t> data, uint8_t manufacturer)
{
	m_data = std::move(data);
	m_manufacturer = manufacturer;
	// Device IDs of the three cart sizes (MAME ngp.cpp notes, likely SNK-specific parts).
	switch (m_data.size()) {
	case 0x80000: m_device_id = 0xab; break;
	case 0x100000: m_device_id = 0x2c; break;
	default: m_device_id = 0x2f; break;
	}
	m_dirty.assign(size_t(block_count()), false);
	m_state = State::Read;
}

int FlashChip::block_count() const
{
	if (m_data.empty())
		return 0;
	// 64 KiB blocks, except the last 64 KiB, which is split 32K + 8K + 8K + 16K.
	return int(m_data.size() / 0x10000) - 1 + 4;
}

bool FlashChip::block_range(int block, uint32_t *start, uint32_t *len) const
{
	const int big = int(m_data.size() / 0x10000) - 1;
	if (block < 0 || block >= block_count())
		return false;
	const uint32_t top = uint32_t(big) * 0x10000;
	if (block < big) {
		*start = uint32_t(block) * 0x10000;
		*len = 0x10000;
		return true;
	}
	static const uint32_t sub_start[4] = { 0x0000, 0x8000, 0xa000, 0xc000 };
	static const uint32_t sub_len[4] = { 0x8000, 0x2000, 0x2000, 0x4000 };
	*start = top + sub_start[block - big];
	*len = sub_len[block - big];
	return true;
}

int FlashChip::block_of(uint32_t off) const
{
	for (int b = 0; b < block_count(); ++b) {
		uint32_t s, l;
		block_range(b, &s, &l);
		if (off >= s && off < s + l)
			return b;
	}
	return -1;
}

void FlashChip::mark_dirty(uint32_t off)
{
	int b = block_of(off);
	if (b >= 0)
		m_dirty[size_t(b)] = true;
}

uint8_t FlashChip::read(uint32_t off) const
{
	if (off >= m_data.size())
		return 0xff;
	if (m_state == State::IdRead) {
		// Auto-select mode: A1..A0 pick manufacturer, device, protect status.
		// Values 0x02/0x80 for the last two follow MAME's ngp.cpp (guess).
		switch (off & 3) {
		case 0: return m_manufacturer;
		case 1: return m_device_id;
		case 2: return 0x02;
		default: return 0x80;
		}
	}
	return m_data[off];
}

bool FlashChip::program(uint32_t off, uint8_t data)
{
	if (off >= m_data.size())
		return false;
	++program_count;
	const uint8_t old = m_data[off];
	m_data[off] = old & data;
	mark_dirty(off);
	if ((old & data) != data) {
		++program_conflicts;
		return false;
	}
	return true;
}

bool FlashChip::erase_block(int block)
{
	uint32_t s, l;
	if (!block_range(block, &s, &l))
		return false;
	std::memset(m_data.data() + s, 0xff, l);
	m_dirty[size_t(block)] = true;
	++erase_count;
	return true;
}

void FlashChip::write(uint32_t off, uint8_t data)
{
	if (m_data.empty())
		return;
	if (data == 0xf0 && m_state != State::Program) {
		m_state = State::Read;
		return;
	}
	switch (m_state) {
	case State::Read:
	case State::IdRead:
		m_state = (is_addr(off, 0x5555) && data == 0xaa) ? State::Unlock1 : m_state;
		break;
	case State::Unlock1:
		m_state = (is_addr(off, 0x2aaa) && data == 0x55) ? State::Unlock2 : State::Read;
		break;
	case State::Unlock2:
		if (!is_addr(off, 0x5555)) {
			m_state = State::Read;
			break;
		}
		switch (data) {
		case 0xa0: m_state = State::Program; break;
		case 0x90: m_state = State::IdRead; break;
		case 0x80: m_state = State::Command80; break;
		case 0x9a: m_state = State::Protect9A; break;
		default: m_state = State::Read; break;
		}
		break;
	case State::Program:
		program(off, data);
		m_state = State::Read;
		break;
	case State::Command80:
		m_state = (is_addr(off, 0x5555) && data == 0xaa) ? State::Command80Unlock1 : State::Read;
		break;
	case State::Command80Unlock1:
		m_state = (is_addr(off, 0x2aaa) && data == 0x55) ? State::Command80Unlock2 : State::Read;
		break;
	case State::Command80Unlock2:
		if (data == 0x30) {
			erase_block(block_of(off));
		} else if (data == 0x10 && is_addr(off, 0x5555)) {
			for (int b = 0; b < block_count(); ++b)
				erase_block(b);
		}
		m_state = State::Read;
		break;
	case State::Protect9A:
		m_state = (is_addr(off, 0x5555) && data == 0xaa) ? State::Protect9AUnlock1 : State::Read;
		break;
	case State::Protect9AUnlock1:
		m_state = (is_addr(off, 0x2aaa) && data == 0x55) ? State::Protect9AUnlock2 : State::Read;
		break;
	case State::Protect9AUnlock2:
		// Block protect: accepted and ignored (nothing in this machine is protected).
		m_state = State::Read;
		break;
	}
}

bool FlashChip::save_dirty(const std::string &path) const
{
	std::FILE *f = std::fopen(path.c_str(), "wb");
	if (!f)
		return false;
	std::fwrite("NGPCFLSH", 1, 8, f);
	uint32_t count = 0;
	for (bool d : m_dirty)
		count += d;
	put32(f, count);
	for (int b = 0; b < block_count(); ++b) {
		if (!m_dirty[size_t(b)])
			continue;
		uint32_t s, l;
		block_range(b, &s, &l);
		put32(f, s);
		put32(f, l);
		std::fwrite(m_data.data() + s, 1, l, f);
	}
	return std::fclose(f) == 0;
}

bool FlashChip::load_dirty(const std::string &path)
{
	std::FILE *f = std::fopen(path.c_str(), "rb");
	if (!f)
		return false;
	char magic[8];
	uint32_t count = 0;
	bool ok = std::fread(magic, 1, 8, f) == 8 && std::memcmp(magic, "NGPCFLSH", 8) == 0 && get32(f, &count);
	for (uint32_t i = 0; ok && i < count; ++i) {
		uint32_t s, l;
		ok = get32(f, &s) && get32(f, &l) && uint64_t(s) + l <= m_data.size() &&
		     std::fread(m_data.data() + s, 1, l, f) == l;
		if (ok)
			mark_dirty(s);
	}
	std::fclose(f);
	return ok;
}

} // namespace ngpc
