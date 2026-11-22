// SPDX-License-Identifier: MIT
#if !defined(_WIN32) && !(defined(__aarch64__) || defined(__x86_64__)) && !defined(CF2_FIBER_UCONTEXT)
#define CF2_FIBER_UCONTEXT 1
#endif
#if defined(CF2_FIBER_UCONTEXT) && !defined(_WIN32)
#define _XOPEN_SOURCE 700
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#endif
#endif

#include "fiber.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(CF2_FIBER_UCONTEXT)
#include <ucontext.h>
#if defined(__clang__)
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif
#endif

namespace cf2rt {

namespace {

bool stack_stats_wanted()
{
#if defined(_WIN32)
	return GetEnvironmentVariableA("CF2_FIBER_STACK_STATS", nullptr, 0) > 0;
#else
	return std::getenv("CF2_FIBER_STACK_STATS") != nullptr;
#endif
}

#if !defined(_WIN32)
constexpr unsigned char kFill = 0xCD;

// Deepest use of a stack that grows down from `top` and was pre-filled with kFill.
size_t untouched_bytes(const void *lo, size_t n)
{
	const unsigned char *p = static_cast<const unsigned char *>(lo);
	size_t i = 0;
	while (i < n && p[i] == kFill)
		++i;
	return i;
}

void report(size_t used, size_t total)
{
	if (used)
		std::fprintf(stderr, "cf2 fiber (%s): deepest stack use %zu of %zu bytes\n", Fiber::backend(), used, total);
}
#endif

} // namespace

#if defined(_WIN32)

const char *Fiber::backend() { return "windows-fibers"; }

struct Fiber::Impl {
	LPVOID host = nullptr;
	LPVOID fiber = nullptr;
	void (*entry)(void *) = nullptr;
	void *arg = nullptr;
	static VOID CALLBACK start(LPVOID p)
	{
		auto *m = static_cast<Impl *>(p);
		m->entry(m->arg);
		std::abort();
	}
};

Fiber::Fiber(size_t stack_bytes, void (*entry)(void *), void *arg) : m(new Impl)
{
	m->entry = entry;
	m->arg = arg;
	if (stack_stats_wanted())
		std::fprintf(stderr, "cf2 fiber (%s): stack use is not measured on Windows\n", backend());
	// Reserve the whole stack, commit 64 KiB; the guard page commits the rest as
	// it is reached. (CreateFiber(n) would commit all n bytes up front.)
	m->fiber = CreateFiberEx(64 * 1024, stack_bytes, FIBER_FLAG_FLOAT_SWITCH, &Impl::start, m);
	if (!m->fiber) {
		delete m;
		throw std::bad_alloc();
	}
}

Fiber::~Fiber()
{
	if (m->fiber)
		DeleteFiber(m->fiber);
	delete m;
}

void Fiber::switch_in()
{
	if (!m->host) {
		m->host = IsThreadAFiber() ? GetCurrentFiber() : ConvertThreadToFiber(nullptr);
		if (!m->host)
			std::abort();
	}
	SwitchToFiber(m->fiber);
}

void Fiber::switch_out() { SwitchToFiber(m->host); }

// Not measured: the OS owns the stack memory, and committed pages are no guide
// (Wine commits the whole reservation up front).
size_t Fiber::stack_used() const { return 0; }

#elif defined(CF2_FIBER_UCONTEXT)

const char *Fiber::backend() { return "ucontext"; }

constexpr size_t kKeepTop = 4096;

struct Fiber::Impl {
	ucontext_t host{}, fiber{};
	void *stack = nullptr;
	size_t stack_bytes = 0;
	bool stats = false;
	void (*entry)(void *) = nullptr;
	void *arg = nullptr;
	static void start(unsigned hi, unsigned lo)
	{
		auto *m = reinterpret_cast<Impl *>((uintptr_t(hi) << 32) | uintptr_t(lo));
		m->entry(m->arg);
		std::abort();
	}
};

Fiber::Fiber(size_t stack_bytes, void (*entry)(void *), void *arg) : m(new Impl)
{
	m->entry = entry;
	m->arg = arg;
	m->stack_bytes = stack_bytes;
	m->stats = stack_stats_wanted();
	m->stack = std::malloc(stack_bytes);
	if (!m->stack) {
		delete m;
		throw std::bad_alloc();
	}
	getcontext(&m->fiber);
	m->fiber.uc_stack.ss_sp = m->stack;
	m->fiber.uc_stack.ss_size = stack_bytes;
	m->fiber.uc_link = nullptr;
	const uintptr_t p = reinterpret_cast<uintptr_t>(m);
	makecontext(&m->fiber, reinterpret_cast<void (*)()>(&Impl::start), 2, unsigned(uint64_t(p) >> 32),
	            unsigned(p & 0xffffffffu));
	// Fill after makecontext(), which on macOS clears the whole stack; leave the
	// top 4 KiB, where it puts the first frame, alone.
	if (m->stats && stack_bytes > kKeepTop)
		std::memset(m->stack, kFill, stack_bytes - kKeepTop);
}

Fiber::~Fiber()
{
	if (m->stats)
		report(stack_used(), m->stack_bytes);
	std::free(m->stack);
	delete m;
}

void Fiber::switch_in() { swapcontext(&m->host, &m->fiber); }
void Fiber::switch_out() { swapcontext(&m->fiber, &m->host); }

size_t Fiber::stack_used() const
{
	return m->stats && m->stack_bytes > kKeepTop ? m->stack_bytes - untouched_bytes(m->stack, m->stack_bytes - kKeepTop)
	                                             : 0;
}

#else  // aarch64 / x86-64 (System V) assembly switch

extern "C" void cf2_fiber_switch(void **save_sp, void *new_sp);
extern "C" void cf2_fiber_start();

#if defined(__APPLE__)
#define CF2_SYM(x) "_" #x
#define CF2_TYPE(x)
#else
#define CF2_SYM(x) #x
#define CF2_TYPE(x) ".type " #x ", %function\n"
#endif

#if defined(__aarch64__)
const char *Fiber::backend() { return "aarch64-asm"; }
// Saves the AAPCS64 callee-saved registers (x19-x30, d8-d15) on the current
// stack, stores SP in *save_sp, switches to new_sp and restores from there.
__asm__(
    ".text\n"
    ".p2align 4\n"
    ".globl " CF2_SYM(cf2_fiber_switch) "\n"
    CF2_TYPE(cf2_fiber_switch)
    CF2_SYM(cf2_fiber_switch) ":\n"
    "  sub sp, sp, #176\n"
    "  stp x19, x20, [sp, #0]\n"
    "  stp x21, x22, [sp, #16]\n"
    "  stp x23, x24, [sp, #32]\n"
    "  stp x25, x26, [sp, #48]\n"
    "  stp x27, x28, [sp, #64]\n"
    "  stp x29, x30, [sp, #80]\n"
    "  stp d8, d9, [sp, #96]\n"
    "  stp d10, d11, [sp, #112]\n"
    "  stp d12, d13, [sp, #128]\n"
    "  stp d14, d15, [sp, #144]\n"
    "  mov x9, sp\n"
    "  str x9, [x0]\n"
    "  mov sp, x1\n"
    "  ldp x19, x20, [sp, #0]\n"
    "  ldp x21, x22, [sp, #16]\n"
    "  ldp x23, x24, [sp, #32]\n"
    "  ldp x25, x26, [sp, #48]\n"
    "  ldp x27, x28, [sp, #64]\n"
    "  ldp x29, x30, [sp, #80]\n"
    "  ldp d8, d9, [sp, #96]\n"
    "  ldp d10, d11, [sp, #112]\n"
    "  ldp d12, d13, [sp, #128]\n"
    "  ldp d14, d15, [sp, #144]\n"
    "  add sp, sp, #176\n"
    "  ret\n"
    ".p2align 4\n"
    ".globl " CF2_SYM(cf2_fiber_start) "\n"
    CF2_TYPE(cf2_fiber_start)
    CF2_SYM(cf2_fiber_start) ":\n"
    "  mov x0, x19\n"
    "  blr x20\n"
    "  brk #0\n");
#elif defined(__x86_64__)
const char *Fiber::backend() { return "x86_64-sysv-asm"; }
// System V: rbx, rbp, r12-r15, MXCSR and the x87 control word. (Win64 would
// also need rdi, rsi, xmm6-15 and the TIB stack fields; Windows uses Fibers.)
// The fiber is entered by `ret` into cf2_fiber_start with RSP 16-byte aligned,
// so `call *%rbx` gives the entry function the ABI's RSP+8 alignment.
__asm__(
    ".text\n"
    ".p2align 4\n"
    ".globl " CF2_SYM(cf2_fiber_switch) "\n"
    CF2_TYPE(cf2_fiber_switch)
    CF2_SYM(cf2_fiber_switch) ":\n"
    "  pushq %rbp\n"
    "  pushq %rbx\n"
    "  pushq %r12\n"
    "  pushq %r13\n"
    "  pushq %r14\n"
    "  pushq %r15\n"
    "  subq $8, %rsp\n"
    "  stmxcsr (%rsp)\n"
    "  fnstcw 4(%rsp)\n"
    "  movq %rsp, (%rdi)\n"
    "  movq %rsi, %rsp\n"
    "  ldmxcsr (%rsp)\n"
    "  fldcw 4(%rsp)\n"
    "  addq $8, %rsp\n"
    "  popq %r15\n"
    "  popq %r14\n"
    "  popq %r13\n"
    "  popq %r12\n"
    "  popq %rbx\n"
    "  popq %rbp\n"
    "  ret\n"
    ".p2align 4\n"
    ".globl " CF2_SYM(cf2_fiber_start) "\n"
    CF2_TYPE(cf2_fiber_start)
    CF2_SYM(cf2_fiber_start) ":\n"
    "  movq %r12, %rdi\n"
    "  callq *%rbx\n"
    "  ud2\n");
#endif

struct Fiber::Impl {
	void *host_sp = nullptr;
	void *fiber_sp = nullptr;
	void *stack = nullptr;
	size_t stack_bytes = 0;
	bool stats = false;
};

Fiber::Fiber(size_t stack_bytes, void (*entry)(void *), void *arg) : m(new Impl)
{
	m->stack_bytes = stack_bytes;
	m->stats = stack_stats_wanted();
	m->stack = std::malloc(stack_bytes);
	if (!m->stack) {
		delete m;
		throw std::bad_alloc();
	}
	if (m->stats)
		std::memset(m->stack, kFill, stack_bytes);
	uintptr_t top = (reinterpret_cast<uintptr_t>(m->stack) + stack_bytes) & ~uintptr_t(15);
#if defined(__aarch64__)
	uint64_t *f = reinterpret_cast<uint64_t *>(top - 176);
	std::memset(f, 0, 176);
	f[0] = reinterpret_cast<uint64_t>(arg);    // x19
	f[1] = reinterpret_cast<uint64_t>(entry);  // x20
	f[10] = 0;                                 // x29: end of frame chain
	f[11] = reinterpret_cast<uint64_t>(&cf2_fiber_start);  // x30
#else
	uint64_t *f = reinterpret_cast<uint64_t *>(top - 64);
	uint32_t csr[2] = { 0x1f80, 0x037f };      // default MXCSR, x87 control word
	std::memcpy(&f[0], csr, 8);
	f[1] = 0;                                  // r15
	f[2] = 0;                                  // r14
	f[3] = 0;                                  // r13
	f[4] = reinterpret_cast<uint64_t>(arg);    // r12
	f[5] = reinterpret_cast<uint64_t>(entry);  // rbx
	f[6] = 0;                                  // rbp: end of frame chain
	f[7] = reinterpret_cast<uint64_t>(&cf2_fiber_start);  // return address
#endif
	m->fiber_sp = f;
}

Fiber::~Fiber()
{
	if (m->stats)
		report(stack_used(), m->stack_bytes);
	std::free(m->stack);
	delete m;
}

void Fiber::switch_in() { cf2_fiber_switch(&m->host_sp, m->fiber_sp); }
void Fiber::switch_out() { cf2_fiber_switch(&m->fiber_sp, m->host_sp); }

size_t Fiber::stack_used() const
{
	return m->stats ? m->stack_bytes - untouched_bytes(m->stack, m->stack_bytes) : 0;
}

#endif

} // namespace cf2rt
