// SPDX-License-Identifier: MIT
// A minimal fiber: a second stack the recompiled CPU runs on, so a machine time
// slice can end in the middle of any recompiled routine and resume there.
// aarch64 and x86-64 (System V) use a small assembly switch; Windows uses the
// Fibers API; anything else uses POSIX ucontext.
#pragma once

#include <cstddef>

namespace cf2rt {

class Fiber {
public:
	// `entry(arg)` runs on the fiber the first time switch_in() is called. It must
	// never return.
	Fiber(size_t stack_bytes, void (*entry)(void *), void *arg);
	~Fiber();
	Fiber(const Fiber &) = delete;
	Fiber &operator=(const Fiber &) = delete;

	void switch_in();   // host -> fiber (returns when the fiber calls switch_out)
	void switch_out();  // fiber -> host

	struct Impl;

private:
	Impl *m;
};

} // namespace cf2rt
