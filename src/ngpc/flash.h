// SPDX-License-Identifier: MIT
// Cartridge flash chip (AMD/Toshiba-style command set) as used by NGP/NGPC carts.
//
// Written for cvs-cf2-decomp. Command sequences and block layout follow the
// description in MAME's BSD-3 ngp.cpp (read for reference) and the usual JEDEC
// unlock protocol; see docs/notes-machine.md.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ngpc {

class FlashChip {
public:
	enum class State : uint8_t {
		Read, Unlock1, Unlock2, Command80, Command80Unlock1, Command80Unlock2,
		IdRead, Program, Protect9A, Protect9AUnlock1, Protect9AUnlock2,
	};

	// size: 0x80000 (4 Mbit), 0x100000 (8 Mbit) or 0x200000 (16 Mbit).
	void attach(std::vector<uint8_t> data, uint8_t manufacturer = 0x98);
	bool present() const { return !m_data.empty(); }
	uint32_t size() const { return uint32_t(m_data.size()); }
	uint8_t device_id() const { return m_device_id; }

	uint8_t read(uint32_t off) const;
	void write(uint32_t off, uint8_t data);
	State state() const { return m_state; }

	// Direct operations used by the HLE BIOS (bypass the command protocol).
	// program() can only clear bits, like the real chip; returns false if a bit
	// would have had to go from 0 to 1.
	bool program(uint32_t off, uint8_t data);
	bool erase_block(int block);
	int block_count() const;
	// Block geometry: start offset and length of a block number, or of the block
	// containing an offset.
	bool block_range(int block, uint32_t *start, uint32_t *len) const;
	int block_of(uint32_t off) const;

	const std::vector<uint8_t> &data() const { return m_data; }
	const std::vector<bool> &dirty_blocks() const { return m_dirty; }
	// Save file: only blocks changed since attach(). Format: "NGPCFLSH", u32 count,
	// then per block {u32 offset, u32 length, bytes}. Little-endian.
	bool save_dirty(const std::string &path) const;
	bool load_dirty(const std::string &path);

	unsigned erase_count = 0, program_count = 0, program_conflicts = 0;

private:
	std::vector<uint8_t> m_data;
	std::vector<bool> m_dirty;
	uint8_t m_manufacturer = 0x98;
	uint8_t m_device_id = 0;
	State m_state = State::Read;
	void mark_dirty(uint32_t off);
};

} // namespace ngpc
