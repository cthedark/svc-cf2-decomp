// SPDX-License-Identifier: MIT
// Tilemap drawing through the display command queue (ROM 0x20096A-0x200A79,
// 0x200FA1-0x201008). Evidence: docs/notes-game.md (2026-11-22).
#include "display.h"

namespace cf2::game::display {

namespace {

// Calibrated against the ROM routines' states (cf2-fntest --cost-report): a
// queued command 152, scrolled 233; drawn at once 152 + 18 per cell + 18 per row
// (a fit of three sizes, 22x15, 32x32 and 34x34, exact to a state).
constexpr int kFillCost = 152, kScrollCost = 81, kCellCost = 18, kRowCost = 18;
constexpr int kPanelCost = 260;  // a command list record through 0x200919 (guess, see list.page)

// 0x20096A: takes the queue for writing. Returns the write pointer; false when
// the queue is full (the lock is released again then).
bool open_queue(Bus &bus, uint32_t &ptr)
{
	Ref<uint8_t> lock(bus, kLock);
	lock = uint8_t(lock | 0x80);
	ptr = bus.read16(kWritePtr);
	if (ptr > kQueueLast) {
		lock = uint8_t(lock & 0x7F);
		return false;
	}
	return true;
}

// 0x200FA1 / 0x200FDB: draws a fill at once. Each row wraps within its 32
// cells; rows step by 64 bytes within the 2 KiB map, keeping the map's high bits.
void draw_now(Bus &bus, uint16_t addr, uint8_t cols, uint8_t rows, uint16_t entry, uint8_t high, bool run,
              FillRegs &out)
{
	uint16_t row = addr & 0x9FC0;
	const uint8_t first = uint8_t(addr & 0x3F);
	uint8_t e = first;
	unsigned r = rows ? rows : 256;  // djnz counters
	do {
		e = first;
		unsigned c = cols ? cols : 256;
		do {
			bus.write16(uint32_t(row) + e, entry);
			if (run)
				++entry;
			e = uint8_t((e + 2) & 0x3F);
			bus.charge(kCellCost);
		} while (--c);
		row = uint16_t(((row + 0x40) & 0x07FF) | (uint16_t(high) << 8));
		bus.charge(kRowCost);
	} while (--r);
	out.row = row;
	out.first = first;
	out.last = e;
	out.entry = entry;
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
	uint32_t ptr = 0;
	const bool open = open_queue(bus, ptr);
	out.ptr = ptr;
	if (!open) {
		out.full = true;
		return out;
	}
	if (flags & SCROLLED) {
		addr = scrolled(bus, addr, flags);
		bus.charge(kScrollCost);
	}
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
	draw_now(bus, addr, cols, rows, entry, out.high, cmd == FILL_RUN, out);
	return out;
}

bool panel(Bus &bus, uint8_t flags, uint16_t addr, uint8_t cols, uint8_t tiles, uint16_t entry)
{
	bus.charge(kPanelCost);
	// 0x200DE4: rows = how often cols fits into tiles (at least once)
	uint8_t left = tiles, rows = 0;
	do {
		++rows;
		left = uint8_t(left - cols);
	} while (left >= cols);
	if (flags & PLANE2)
		addr = uint16_t(addr + 0x800);
	uint32_t ptr = 0;
	if (!open_queue(bus, ptr))
		return false;
	if (flags & SCROLLED) {
		addr = scrolled(bus, addr, flags);
		bus.charge(kScrollCost);
	}
	bus.write8(ptr + 0, kPanel);
	bus.write8(ptr + 1, flags);
	bus.write16(ptr + 2, addr);
	bus.write8(ptr + 4, cols);
	bus.write8(ptr + 5, rows);
	bus.write16(ptr + 6, entry);
	bus.write16(kWritePtr, uint16_t(ptr + 8));
	Ref<uint8_t> count(bus, kCount);
	count = uint8_t(count + 1);
	Ref<uint8_t> lock(bus, kLock);
	lock = uint8_t(lock & 0x7F);
	return true;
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
