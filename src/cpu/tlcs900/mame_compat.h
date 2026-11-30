// SPDX-License-Identifier: MIT
// Minimal stand-ins for the MAME core types used by the adapted TLCS-900 files
// (PAIR, BIT, u8..u64, offs_t, logerror). Written for cvs-cf2-decomp; it holds
// no MAME code, only the same names so the BSD-3 files compile unchanged.
#pragma once

#include <bit>
#include <cstdarg>
#include <cstdint>

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using s8 = std::int8_t;
using s16 = std::int16_t;
using s32 = std::int32_t;
using s64 = std::int64_t;
using offs_t = std::uint32_t;

static_assert(std::endian::native == std::endian::little, "PAIR layout assumes a little-endian host");

// A 32-bit value viewed as bytes, words or the whole: b.l is bits 0-7, b.h bits 8-15,
// b.h2 bits 16-23, b.h3 bits 24-31; w.l bits 0-15, w.h bits 16-31.
union PAIR {
	struct { u8 l, h, h2, h3; } b;
	struct { u16 l, h; } w;
	struct { s8 l, h, h2, h3; } sb;
	struct { s16 l, h; } sw;
	u32 d;
	s32 sd;
};

template <typename T, typename U>
constexpr T BIT(T x, U n) noexcept { return (x >> n) & T(1); }

template <typename T, typename U, typename V>
constexpr T BIT(T x, U n, V w) noexcept { return (x >> n) & ((T(1) << w) - 1); }

namespace tlcs900_compat {
// Where the core's diagnostic messages go. The machine installs a sink that
// records them (with the PC) so the runner can report unimplemented opcodes.
using log_sink = void (*)(void *ctx, const char *msg);
void set_log_sink(log_sink sink, void *ctx);
void vlog(const char *fmt, va_list ap);
} // namespace tlcs900_compat

#define ATTR_COLD
