// SPDX-License-Identifier: MIT
// Read-only view of the emulated CPU address space for the bot. The bot only
// reads memory (work RAM 0x4000-0x6FFF and the cartridge ROM at 0x200000-) and
// never writes it; its only output is the joypad bits.
#pragma once

#include <cstdint>
#include <functional>

namespace cf2bot {

class Memory {
public:
	using Peek = std::function<uint8_t(uint32_t)>;
	explicit Memory(Peek peek) : m_peek(std::move(peek)) {}

	uint8_t u8(uint32_t a) const { return m_peek(a); }
	uint16_t u16(uint32_t a) const { return uint16_t(u8(a) | (u8(a + 1) << 8)); }
	uint32_t u32(uint32_t a) const { return uint32_t(u16(a)) | (uint32_t(u16(a + 2)) << 16); }
	uint32_t u24(uint32_t a) const { return uint32_t(u16(a)) | (uint32_t(u8(a + 2)) << 16); }

private:
	Peek m_peek;
};

} // namespace cf2bot
