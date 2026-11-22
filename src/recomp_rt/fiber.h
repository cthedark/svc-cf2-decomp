// SPDX-License-Identifier: MIT
// A minimal fiber: a second stack the recompiled CPU runs on, so a machine time
// slice can end in the middle of any recompiled routine and resume there.
//   Windows (MSVC, clang-cl, mingw-w64): the Fibers API.
//   aarch64 and x86-64 elsewhere (macOS, Linux, BSD): a small assembly switch
//     (AAPCS64 / System V; Win64 never uses it).
//   Anything else, or -DCF2_FIBER_UCONTEXT=1: POSIX ucontext.
// See docs/notes-platforms.md.
#pragma once

#include <cstddef>

namespace cf2rt {

class Fiber {
public:
	// `entry(arg)` runs on the fiber the first time switch_in() is called. It must
	// never return. `stack_bytes` is reserved address space; on Windows only a
	// small part is committed up front and the rest on demand.
	Fiber(size_t stack_bytes, void (*entry)(void *), void *arg);
	~Fiber();
	Fiber(const Fiber &) = delete;
	Fiber &operator=(const Fiber &) = delete;

	void switch_in();   // host -> fiber (returns when the fiber calls switch_out)
	void switch_out();  // fiber -> host

	// Deepest stack use so far in bytes, or 0 when not measured. Measured only
	// when the environment variable CF2_FIBER_STACK_STATS is set at construction
	// (the stack is then pre-filled), and never on Windows. The destructor then
	// prints it to stderr.
	size_t stack_used() const;
	static const char *backend();  // "aarch64-asm", "x86_64-sysv-asm", "ucontext", "windows-fibers"

	struct Impl;

private:
	Impl *m;
};

} // namespace cf2rt
