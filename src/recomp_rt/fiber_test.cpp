// SPDX-License-Identifier: MIT
// cf2-fiber-test: checks the recompiler runtime's fiber on this platform without a
// ROM (ctest "fiber"): many switches with live values on both sides, C++
// exceptions thrown and caught on the fiber, stack alignment at entry, and deep
// recursion on the fiber stack. Also prints the backend and the tail-call mode.
#include "fiber.h"
#include "rt.h"

#include <cstdint>
#include <cstdio>
#include <stdexcept>

namespace {

int g_failures = 0;
#define EXPECT(x)                                                                  \
	do {                                                                           \
		if (!(x)) {                                                                \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x);               \
			++g_failures;                                                          \
		}                                                                          \
	} while (0)

struct Ctx {
	cf2rt::Fiber *fiber = nullptr;
	int mode = 0;
	volatile long counter = 0;
	long rounds = 0;
	uintptr_t align_mod = 1;
	long thrown = 0, caught = 0;
	size_t depth_reached = 0;
};

// Keeps several values live across a switch so callee-saved registers matter.
long churn(Ctx &x, long rounds)
{
	long a = 1, b = 2, c = 3, d = 5, e = 7;
	double fa = 1.5, fb = 2.25, fc = -3.0;
	for (long i = 0; i < rounds; ++i) {
		a += b; b ^= c; c += d * 3; d += e; e += a & 15;
		fa = fa * 1.0001 + fb; fb -= 0.5; fc += fa * 0.25;
		x.counter = x.counter + 1;
		x.fiber->switch_out();
	}
	return a + b + c + d + e + long(fa + fb + fc);
}

long churn_reference(long rounds)
{
	long a = 1, b = 2, c = 3, d = 5, e = 7;
	double fa = 1.5, fb = 2.25, fc = -3.0;
	for (long i = 0; i < rounds; ++i) {
		a += b; b ^= c; c += d * 3; d += e; e += a & 15;
		fa = fa * 1.0001 + fb; fb -= 0.5; fc += fa * 0.25;
	}
	return a + b + c + d + e + long(fa + fb + fc);
}

#if defined(_MSC_VER) && !defined(__clang__)
#define CF2_NOINLINE __declspec(noinline)
#else
#define CF2_NOINLINE __attribute__((noinline))
#endif

// Recursion with ~1 KiB frames that the compiler cannot turn into a loop.
CF2_NOINLINE size_t recurse(volatile char *prev, size_t n)
{
	volatile char frame[1000];
	frame[0] = char(n);
	frame[999] = prev ? prev[0] : 0;
	if (n == 0)
		return 1;
	return recurse(frame, n - 1) + size_t(frame[0] == char(n));
}

CF2_NOINLINE void thrower(long i)
{
	if (i % 3 == 0)
		throw std::runtime_error("on the fiber");
}

long g_result = 0;

void entry(void *p)
{
	Ctx &x = *static_cast<Ctx *>(p);
	alignas(16) volatile char probe[16] = {};
	x.align_mod = reinterpret_cast<uintptr_t>(&probe[0]) % 16;
	for (;;) {
		switch (x.mode) {
		case 0:
			g_result = churn(x, x.rounds);
			break;
		case 1:
			for (long i = 0; i < 300; ++i) {
				try {
					++x.thrown;
					thrower(i);
					--x.thrown;
				} catch (const std::exception &) {
					++x.caught;
				}
				if (i % 50 == 0)
					x.fiber->switch_out();
			}
			break;
		case 2:
			x.depth_reached = recurse(nullptr, 16000);  // about 16 MB of stack
			break;
		}
		x.mode = -1;
		x.fiber->switch_out();
	}
}

void run_until_done(Ctx &x)
{
	while (x.mode != -1)
		x.fiber->switch_in();
}

} // namespace

int main()
{
#if defined(CF2_TRAMPOLINE)
	const char *tail = "trampoline (no guaranteed tail calls)";
#else
	const char *tail = "musttail";
#endif
	std::printf("fiber backend: %s\ntail calls between generated routines: %s\n", cf2rt::Fiber::backend(), tail);

	Ctx x;
	cf2rt::Fiber fiber(size_t(64) << 20, &entry, &x);
	x.fiber = &fiber;

	// 1: switches with live state on both sides
	x.mode = 0;
	x.rounds = 200000;
	long host_a = 11, host_b = 13;
	double host_f = 0.125;
	long switches = 0;
	while (x.mode != -1) {
		fiber.switch_in();
		++switches;
		host_a = host_a * 3 + 1;
		host_b ^= host_a;
		host_f = host_f * 0.5 + 1.0;
	}
	EXPECT(x.counter == x.rounds);
	EXPECT(switches == x.rounds + 1);
	EXPECT(g_result == churn_reference(x.rounds));
	{
		long a = 11, b = 13;
		double f = 0.125;
		for (long i = 0; i < switches; ++i) {
			a = a * 3 + 1;
			b ^= a;
			f = f * 0.5 + 1.0;
		}
		EXPECT(a == host_a && b == host_b && f == host_f);
	}
	EXPECT(x.align_mod == 0);
	std::printf("switches: %ld, stack alignment at entry ok: %s\n", switches, x.align_mod == 0 ? "yes" : "no");

	// 2: exceptions thrown and caught on the fiber, with switches in between
	x.mode = 1;
	run_until_done(x);
	EXPECT(x.caught == 100);
	EXPECT(x.thrown == 100);
	std::printf("exceptions caught on the fiber: %ld\n", x.caught);

	// 3: deep recursion on the fiber stack
	x.mode = 2;
	run_until_done(x);
	EXPECT(x.depth_reached == 16001);
	std::printf("recursion depth on the fiber: %zu frames\n", x.depth_reached);
	if (const size_t used = fiber.stack_used())
		std::printf("deepest stack use: %zu bytes\n", used);

	std::printf(g_failures ? "fiber test FAILED (%d)\n" : "fiber test OK\n", g_failures);
	return g_failures ? 1 : 0;
}
