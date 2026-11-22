// SPDX-License-Identifier: MIT
// Tilemap drawing through the display command queue (ROM 0x20096A-0x200A79,
// 0x200FA1-0x201008). Evidence: docs/notes-game.md (2026-11-22).
#include "display.h"

namespace cf2::game::display {

namespace {

constexpr int kFillCost = 120, kCellCost = 30;

// 0x20096A: takes the queue for writing. Returns the write pointer, or 0 when
// the queue is full (the lock is released again then).
uint32_t open_queue(Bus &bus)
{
	Ref<uint8_t> lock(bus, kLock);
	lock = uint8_t(lock | 0x80);
	const uint16_t ptr = bus.read16(kWritePtr);
	if (ptr > kQueueLast) {
		lock = uint8_t(lock & 0x7F);
		return 0;
	}
	return ptr;
}

// 0x200FA1 / 0x200FDB: draws a fill at once. Each row wraps within its 32
// cells; rows step by 64 bytes within the 2 KiB map, keeping the map's high bits.
void draw_now(Bus &bus, uint16_t addr, uint8_t cols, uint8_t rows, uint16_t entry, uint8_t high, bool run)
{
	uint16_t row = addr & 0x9FC0;
	const uint8_t first = uint8_t(addr & 0x3F);
	unsigned r = rows ? rows : 256;  // djnz counters
	do {
		uint8_t e = first;
		unsigned c = cols ? cols : 256;
		do {
			bus.write16(uint32_t(row) + e, entry);
			if (run)
				++entry;
			e = uint8_t((e + 2) & 0x3F);
			bus.charge(kCellCost);
		} while (--c);
		row = uint16_t(((row + 0x40) & 0x07FF) | (uint16_t(high) << 8));
	} while (--r);
}

} // namespace

uint16_t map_address(uint8_t x, uint8_t y, uint8_t flags)
{
	// `sll 3,A; srl 2,WA; add W,0x90`: the column is taken modulo 32
	uint16_t a = uint16_t((uint16_t(y) << 8 | uint8_t(x << 3)) >> 2);
	uint8_t high = uint8_t((a >> 8) + 0x90);
	if (flags & PLANE2)
		high = uint8_t(high + 8);
	return uint16_t(high << 8 | (a & 0xFF));
}

uint16_t scrolled(Bus &bus, uint16_t addr, uint8_t flags)
{
	const uint16_t scroll = bus.read16((flags & PLANE2) ? kScrollPlane2 : kScrollPlane1);  // x | y << 8
	const uint8_t sx = uint8_t(scroll & 0xF8), sy = uint8_t((scroll >> 8) >> 3);
	uint16_t offset = uint16_t((uint16_t(sy) << 8 | sx) >> 2);  // 64 * (y / 8) + 2 * (x / 8)
	// wrap within the row: the column part may not carry into the next row
	if (uint8_t((addr & 0x3F) + (offset & 0x3F)) >= 0x40)
		offset = uint16_t(offset - 0x40);
	return uint16_t((addr & 0xF800) | ((offset + addr) & 0x07FF));
}

FillRegs fill_cmd(Bus &bus, Command cmd, uint8_t x, uint8_t y, uint8_t cols, uint8_t rows, uint16_t entry,
                  uint8_t flags)
{
	FillRegs out;
	bus.charge(kFillCost);
	uint16_t addr = map_address(x, y, flags);
	out.addr = addr;
	const uint32_t ptr = open_queue(bus);
	if (!ptr) {
		out.full = true;
		return out;
	}
	out.ptr = ptr;
	if (flags & SCROLLED)
		addr = scrolled(bus, addr, flags);
	out.addr = addr;
	out.high = uint8_t((addr >> 8) & 0x98);
	Ref<uint8_t> lock(bus, kLock);
	if (!(flags & NOW)) {
		bus.write8(ptr + 0, cmd);
		bus.write8(ptr + 1, out.high);
		bus.write16(ptr + 2, addr);
		bus.write8(ptr + 4, cols);
		bus.write8(ptr + 5, rows);
		bus.write16(ptr + 6, entry);
		out.ptr = ptr + 8;
		bus.write16(kWritePtr, uint16_t(out.ptr));
		Ref<uint8_t> count(bus, kCount);
		count = uint8_t(count + 1);
		lock = uint8_t(lock & 0x7F);
		out.queued = true;
		return out;
	}
	lock = uint8_t(lock & 0x7F);
	draw_now(bus, addr, cols, rows, entry, out.high, cmd == FILL_RUN);
	return out;
}

bool fill(Bus &bus, uint8_t x, uint8_t y, uint8_t cols, uint8_t rows, uint16_t entry, uint8_t flags)
{
	return !fill_cmd(bus, FILL, x, y, cols, rows, entry, flags).full;
}

bool fill_run(Bus &bus, uint8_t x, uint8_t y, uint8_t cols, uint8_t rows, uint16_t entry, uint8_t flags)
{
	return !fill_cmd(bus, FILL_RUN, x, y, cols, rows, entry, flags).full;
}

} // namespace cf2::game::display
