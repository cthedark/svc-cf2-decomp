// SPDX-License-Identifier: MIT
// The task list walker (ROM 0x200158-0x200194) and record release
// (0x2025BB-0x20262A). Evidence: docs/notes-game.md (2026-11-22).
#include "task.h"

#include <initializer_list>

namespace cf2::game::task {

namespace {

constexpr uint32_t kBigRing = 0x4F80, kBigGiveBack = 0x4FC0, kBigInUse = 0x4FC9;
constexpr uint32_t kSmallRing = 0x4FA0, kSmallGiveBack = 0x4FC4, kSmallInUse = 0x4FCA, kSmallCount = 0x4FCC;
constexpr uint16_t kBigRingBytes = 0x20;
constexpr int kRecordCost = 45, kFreeCost = 120;

// Puts `record` back into a pool's ring of free record pointers.
void give_back(Bus &bus, Regs &r, uint32_t ring, uint32_t index_var, uint32_t in_use, uint16_t ring_bytes)
{
	const uint16_t index = bus.read16(index_var);
	r.xhl = uint16_t(ring + index);
	bus.write16(r.xhl, lo16(r.xiz));
	bus.write8(in_use, uint8_t(bus.read8(in_use) - 1));
	const uint16_t next = uint16_t(index + 2);
	bus.write16(index_var, next);
	r.f = flags_cp<uint16_t>(r.f, next, ring_bytes);
	if (next >= ring_bytes)
		bus.write16(index_var, 0);
}

} // namespace

void free_record(Bus &bus, Regs &r)
{
	bus.charge(kFreeCost);
	TaskRecord rec(bus, r.xiz);
	const uint16_t prev = rec.prev, next = rec.next;
	r.xhl = prev;
	r.xde = next;
	bus.write16(uint32_t(prev) + 6, next);
	bus.write16(uint32_t(next) + 4, prev);
	const uint8_t pool = rec.pool;
	r.f = flags_cp<uint8_t>(r.f, pool, TaskRecord::BIG);
	if (pool == TaskRecord::BIG)
		return give_back(bus, r, kBigRing, kBigGiveBack, kBigInUse, kBigRingBytes);
	for (uint8_t p : { uint8_t(TaskRecord::SMALL), uint8_t(TaskRecord::SMALL2), uint8_t(TaskRecord::STATIC) }) {
		r.f = flags_cp<uint8_t>(r.f, pool, p);
		if (pool == p)
			break;
	}
	if (pool == TaskRecord::STATIC)
		return;  // static records are only unlinked
	// the small pool's ring holds 0x4FCC pointers
	r.xde = uint16_t(bus.read8(kSmallCount) * 2);
	give_back(bus, r, kSmallRing, kSmallGiveBack, kSmallInUse, lo16(r.xde));
}

void run_list(Bus &bus, Regs &r)
{
	r.xiz = TaskRecord::kHead;
	bool head = true;  // the head record runs with no checks (jr 0x20017E)
	for (;;) {
		bus.charge(kRecordCost);
		bool run = true;
		if (!head) {
			TaskRecord rec(bus, r.xiz);
			const uint8_t priority = rec.priority;
			r.f = flags_cp<uint8_t>(r.f, priority, TaskRecord::kTailPriority);
			if (priority == TaskRecord::kTailPriority)
				return;
			const uint8_t kill = rec.kill;
			r.f = flags_cp<uint8_t>(r.f, kill, 0);
			if (kill) {  // removed before its step
				r.xix = rec.next;
				free_record(bus, r);
				r.xiz = r.xix;
				continue;
			}
			const uint16_t pause = bus.read16(kPauseWord);
			set_lo16(r.xwa, pause);
			r.f = flags_bit(r.f, pause & 0x8000);
			run = !(pause & 0x8000);
		}
		head = false;
		if (run) {
			r.xix = bus.read32(r.xiz);
			bus.call_rom(r.xix, r);  // the step: XIZ = its record, registers as left by the last step
		}
		// the step may have set its own kill flag
		TaskRecord rec(bus, r.xiz);
		r.xix = rec.next;
		const uint8_t kill = rec.kill;
		r.f = flags_cp<uint8_t>(r.f, kill, 0);
		if (kill)
			free_record(bus, r);
		r.xiz = r.xix;
	}
}

} // namespace cf2::game::task
