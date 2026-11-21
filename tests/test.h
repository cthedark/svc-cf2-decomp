// SPDX-License-Identifier: MIT
// Tiny test harness: each suite is a function registered by name.
#pragma once

#include <cstdio>
#include <functional>
#include <map>
#include <string>

namespace t {
inline int &failures() { static int f = 0; return f; }
inline std::map<std::string, std::function<void()>> &suites()
{
	static std::map<std::string, std::function<void()>> s;
	return s;
}
struct Register {
	Register(const char *name, std::function<void()> fn) { suites()[name] = std::move(fn); }
};
} // namespace t

#define TEST_SUITE(name) \
	static void suite_##name(); \
	static t::Register reg_##name(#name, suite_##name); \
	static void suite_##name()

#define CHECK(cond) \
	do { \
		if (!(cond)) { \
			std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
			++t::failures(); \
		} \
	} while (0)

#define CHECK_EQ(a, b) \
	do { \
		auto va_ = (a); \
		auto vb_ = (b); \
		if (!(va_ == vb_)) { \
			std::fprintf(stderr, "%s:%d: CHECK_EQ failed: %s (0x%llx) != %s (0x%llx)\n", __FILE__, __LINE__, #a, \
			             (unsigned long long)va_, #b, (unsigned long long)vb_); \
			++t::failures(); \
		} \
	} while (0)
