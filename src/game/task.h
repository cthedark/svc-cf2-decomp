// SPDX-License-Identifier: MIT
// Tasks: how CF2 runs code that spans frames.
//
// A task is a record in RAM whose first 4 bytes hold a resume address (a ROM
// code address). Once per game tick something calls that address with XIZ
// pointing at the record. The code does one frame's worth of work, stores the
// address to resume at next tick ("continuation") into the record and returns.
// Waiting is a step that returns until a condition holds; a delay is a counter
// in the record that the step counts down.
//
// Who runs tasks (docs/notes-game.md, 2026-11-22):
//   - the main loop (0x2000FB) calls the two fixed slots 0x4100 (the dialogue
//     box, src/game/dialogue.h) and 0x4180 every tick;
//   - the task list walker (0x200158) runs the linked list of 0x40-byte task
//     records from 0x4000 (TaskRecord below).
#pragma once

#include "bus.h"
#include "regs.h"

#include <cstdint>

namespace cf2::game::task {

// The two fixed task slots the main loop runs (in this order) every tick.
constexpr uint32_t kDialogueSlot = 0x4100;
constexpr uint32_t kSecondSlot = 0x4180;

// A task as its steps see it: the resume address at +0 and, by convention, a
// frame counter at +0x0E. Readable steps say which step runs next with
// `resume_at` (a ROM address: the ROM's own code and scheduler read it).
struct Slot {
	Ref<uint32_t> resume;  // +0x00: CPU address of the next step
	Ref<uint8_t> timer;    // +0x0E: frames left in a delay step

	explicit Slot(Bus &b, uint32_t addr) : resume(b, addr), timer(b, addr + 0x0E), m_addr(addr) {}
	uint32_t addr() const { return m_addr; }
	void resume_at(uint32_t step) { resume = step; }

private:
	uint32_t m_addr;
};

// A record of the task list: a doubly linked list sorted by priority, from the
// head record 0x4000 (priority 0, always run) to the tail 0x4040 (priority
// 0xFF, never run). Records come from two pools (set up by 0x202650):
//   big:   16 x 0x80 bytes at 0x4380, free ring of 16 pointers at 0x4F80
//          (take index 0x4FC2, give-back index 0x4FC0, in use 0x4FC9);
//   small: 0x4B80, 16 x 0x40 or 4 x 0x100 bytes (0x4FC8 = 0x10 / 0x20 says which,
//          0x4FCC = how many), ring at 0x4FA0 (0x4FC6 take, 0x4FC4 give back, 0x4FCA in use);
// plus "static" records (pool 3) that are linked in but never given back.
// When no record is free the allocator returns the dummy record 0x4340.
struct TaskRecord {
	static constexpr uint32_t kHead = 0x4000, kTail = 0x4040, kDummy = 0x4340;
	static constexpr uint8_t kTailPriority = 0xFF;
	enum Pool : uint8_t { BIG = 0, SMALL = 1, SMALL2 = 2, STATIC = 3 };
	Ref<uint32_t> resume;    // +0x00: next step
	Ref<uint16_t> prev;      // +0x04: RAM address of the previous record
	Ref<uint16_t> next;      // +0x06: of the next record
	Ref<uint8_t> priority;   // +0x08: list order (ascending); 0xFF = the tail
	Ref<uint8_t> kill;       // +0x09: non-zero = remove the record (before or after its step)
	Ref<uint8_t> pool;       // +0x0A: Pool
	Ref<uint16_t> parent;    // +0x0C: the record (XIZ) of the code that created it

	explicit TaskRecord(Bus &b, uint32_t addr)
	    : resume(b, addr), prev(b, addr + 4), next(b, addr + 6), priority(b, addr + 8), kill(b, addr + 9),
	      pool(b, addr + 0x0A), parent(b, addr + 0x0C)
	{
	}
};

// Busy-flag word: bit 15 set = the walker skips every task's step (a pause).
constexpr uint32_t kPauseWord = 0x5AEC;

// 0x200158: one tick of the task list. Every record from the head to the tail
// runs its step (call of its resume address with XIZ = the record), unless the
// pause bit is set; a record whose kill flag is set before or after its step is
// unlinked and given back to its pool.
//
// The ROM passes the CPU registers on from one step to the next, and some steps
// read registers they did not set (docs/notes-game.md), so `r` carries the
// registers through the walk exactly as the ROM walker leaves them: it is the
// walker's registers at entry and is left as the ROM walker would leave them.
void run_list(Bus &bus, Regs &r);
// 0x2025BB: unlinks record r.xiz and gives it back to its pool. Leaves XDE, XHL
// and F as the ROM routine does.
void free_record(Bus &bus, Regs &r);

} // namespace cf2::game::task
