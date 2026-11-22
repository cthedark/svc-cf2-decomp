// SPDX-License-Identifier: MIT
#include "test.h"

#include "ngpc/coverage.h"

#include <map>

using ngpc::Coverage;

TEST_SUITE(coverage)
{
	CHECK_EQ(Coverage::classify("call 0x256866"), Coverage::K_CALL);
	CHECK_EQ(Coverage::classify("call NZ,0x20ac46"), Coverage::K_CALL);
	CHECK_EQ(Coverage::classify("call T,XIX"), Coverage::K_CALL_X);
	CHECK_EQ(Coverage::classify("calr 0x200100"), Coverage::K_CALL);
	CHECK_EQ(Coverage::classify("jp T,(XIX+0x04)"), Coverage::K_JUMP_X);
	CHECK_EQ(Coverage::classify("jp 0x200100"), Coverage::K_JUMP);
	CHECK_EQ(Coverage::classify("jr NZ,0x2000fb"), Coverage::K_JUMP);
	CHECK_EQ(Coverage::classify("djnz B,0x2000fb"), Coverage::K_JUMP);
	CHECK_EQ(Coverage::classify("ret"), Coverage::K_RET);
	CHECK_EQ(Coverage::classify("ret Z"), Coverage::K_RET);
	CHECK_EQ(Coverage::classify("reti"), Coverage::K_RETI);
	CHECK_EQ(Coverage::classify("swi 1"), Coverage::K_SWI);
	CHECK_EQ(Coverage::classify("ld (0x5af0),0x00"), Coverage::K_OTHER);

	// A tiny program, described by its decoded instructions:
	//   200000 call 200100 (4)   200004 nop (1)   200005 jp 200010 (4)
	//   200010 nop (1)            200011 nop (1)
	//   200100 nop (1)            200101 ret (1)
	//   300000 handler: nop, reti
	//   FF1300 vector stub (2 bytes, jumps to the handler)
	std::map<uint32_t, Coverage::Decoded> prog = {
		{ 0x200000, { 4, Coverage::K_CALL } }, { 0x200004, { 1, Coverage::K_OTHER } },
		{ 0x200005, { 4, Coverage::K_JUMP } }, { 0x200010, { 1, Coverage::K_OTHER } },
		{ 0x200011, { 1, Coverage::K_OTHER } }, { 0x200100, { 1, Coverage::K_OTHER } },
		{ 0x200101, { 1, Coverage::K_RET } }, { 0x300000, { 1, Coverage::K_OTHER } },
		{ 0x300001, { 1, Coverage::K_RETI } }, { 0xff1300, { 2, Coverage::K_OTHER } },
	};
	Coverage c([&prog](uint32_t pc) { return prog.at(pc); });
	c.root = 0x200000;
	uint32_t sp = 0x6c00;
	c.step(0x200000, sp, 0);
	// An interrupt arrives right after the call: the stub runs before the callee.
	sp -= 4;  // return address of the call
	sp -= 6;  // interrupt frame
	c.step(0xff1300, sp, 0);
	c.step(0x300000, sp, 0);
	c.step(0x300001, sp, 0);
	sp += 6;
	c.step(0x200100, sp, 0);  // RETI lands on the call target
	c.step(0x200101, sp, 0);
	sp += 4;
	c.step(0x200004, sp, 1);
	c.step(0x200005, sp, 1);
	c.step(0x200010, sp, 1);
	c.step(0x200011, sp, 1);

	auto &t = c.targets();
	CHECK(t.count(0x200100) && t.at(0x200100).kinds == Coverage::T_CALL);
	CHECK(t.count(0x300000) && t.at(0x300000).kinds == Coverage::T_VECTOR);
	CHECK(t.count(0x200010) && t.at(0x200010).kinds == Coverage::T_JUMP);
	CHECK_EQ(t.at(0x200010).first_frame, 1u);
	CHECK_EQ(t.count(0x200004), 0u);  // a return is not a target
	CHECK_EQ(t.size(), 3u);
	CHECK_EQ(c.unexplained(), 0u);

	auto &in = c.insns();
	CHECK_EQ(in.size(), 10u);
	CHECK_EQ(in.at(0x200101).owner, 0x200100u);
	CHECK_EQ(in.at(0x300001).owner, 0x300000u);
	CHECK_EQ(in.at(0x200011).owner, 0x200000u);  // back in the root after the return
}

TEST_SUITE(coverage_repeat)
{
	// A block instruction (ldir) is fed at the same pc once per iteration: no transfer.
	std::map<uint32_t, Coverage::Decoded> prog = {
		{ 0x200000, { 2, Coverage::K_OTHER } }, { 0x200002, { 1, Coverage::K_OTHER } },
	};
	Coverage c([&prog](uint32_t pc) { return prog.at(pc); });
	c.root = 0x200000;
	for (int i = 0; i < 5; ++i)
		c.step(0x200000, 0x6c00, 0);
	c.step(0x200002, 0x6c00, 0);
	CHECK_EQ(c.unexplained(), 0u);
	CHECK_EQ(c.targets().size(), 0u);
	CHECK_EQ(c.insns().size(), 2u);
}
