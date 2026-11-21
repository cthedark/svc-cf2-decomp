// SPDX-License-Identifier: MIT
// Stand-ins for the MAME disassembler interface (util::disasm_interface,
// data_buffer, util::string_format/stream_format) so MAME's BSD-3 dasm900.cpp
// compiles unchanged. Written for cvs-cf2-decomp; no MAME code.
#pragma once

#include "mame_compat.h"

#include <cstdio>
#include <functional>
#include <ostream>
#include <string>
#include <type_traits>
#include <utility>

namespace util {

namespace detail {
template <typename T> auto fmt_arg(const T &v)
{
	if constexpr (std::is_same_v<T, std::string>)
		return v.c_str();
	else
		return v;
}
} // namespace detail

template <typename... Args>
std::string string_format(const char *fmt, const Args &...args)
{
	char buf[256];
	if constexpr (sizeof...(Args) == 0)
		std::snprintf(buf, sizeof(buf), "%s", fmt);
	else
		std::snprintf(buf, sizeof(buf), fmt, detail::fmt_arg(args)...);
	return buf;
}

template <typename... Args>
void stream_format(std::ostream &os, const char *fmt, const Args &...args)
{
	os << string_format(fmt, args...);
}

class disasm_interface {
public:
	// Flags returned with the instruction length, as in MAME.
	static constexpr u32 SUPPORTED = 0x80000000;
	static constexpr u32 STEP_OUT = 0x40000000;
	static constexpr u32 STEP_OVER = 0x20000000;
	static constexpr u32 STEP_COND = 0x10000000;
	static constexpr u32 LENGTHMASK = 0x0000ffff;

	// Byte reader over the CPU address space.
	class data_buffer {
	public:
		explicit data_buffer(std::function<u8(offs_t)> read) : m_read(std::move(read)) {}
		u8 r8(offs_t pc) const { return m_read(pc & 0xffffff); }
	private:
		std::function<u8(offs_t)> m_read;
	};

	virtual ~disasm_interface() = default;
	virtual u32 opcode_alignment() const = 0;
	virtual offs_t disassemble(std::ostream &stream, offs_t pc, const data_buffer &opcodes, const data_buffer &params) = 0;
};

} // namespace util

using util::string_format;
