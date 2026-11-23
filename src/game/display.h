// SPDX-License-Identifier: MIT
// Tilemap drawing through the display command queue.
//
// The game does not write scroll-plane maps directly while its logic runs. It
// appends 8-byte commands to a queue in RAM (0x500A-0x5067, write pointer
// 0x5106, count 0x5102) and the VBlank side (0x200F29, opcode table 0x200F5E)
// carries them out. A command can also be run at once (flag NOW). Byte 0x510B
// bit 7 is held while a command is being written, so the consumer skips the
// queue then. Evidence: docs/notes-game.md (2026-11-22).
#pragma once

#include "bus.h"

#include <cstdint>

namespace cf2::game::display {

constexpr uint32_t kQueue = 0x500A;      // first command
constexpr uint32_t kQueueLast = 0x5060;  // a command may start at most here
constexpr uint32_t kWritePtr = 0x5106;   // u16: where the next command goes
constexpr uint32_t kCount = 0x5102;      // u8: commands queued
constexpr uint32_t kLock = 0x510B;       // bit 7: a command is being written

// Shadow scroll offsets the scroll-relative flag uses (x, y per plane).
constexpr uint32_t kScrollPlane1 = 0x4FF4, kScrollPlane2 = 0x4FF6;

// Map flags (the ROM passes them in H).
enum MapFlag : uint8_t {
	NOW = 0x04,       // draw at once instead of queueing
	SCROLLED = 0x08,  // x/y are screen cells: add the plane's scroll offset
	PLANE2 = 0x80,    // scroll plane 2 (map 0x9800) instead of plane 1 (0x9000)
};

// Opcodes of the queued commands (0x200F5E).
enum Command : uint8_t {
	FILL = 1,      // the same map entry in every cell
	FILL_RUN = 2,  // the entry counts up by one per cell (consecutive tiles)
	FRAME = 6,     // a window frame (0x200D03)
	ERASE = 0x0B,  // a window erase (0x200F0A)
};

// A 32x32 map address for cell (x, y): 0x9000 + 64y + 2x (x taken modulo 32,
// y modulo 64 with the high byte wrapping), plane 2 at +0x800.
uint16_t map_address(uint8_t x, uint8_t y, uint8_t flags);
// 0x200984: moves a map address by the plane's scroll offset, wrapping within
// the row and within the 2 KiB map.
uint16_t scrolled(Bus &bus, uint16_t addr, uint8_t flags);

// 0x2009DB: fills cols x rows cells from (x, y) with map entry `entry`.
// 0x200A31: the same, the entry counting up by one per cell, row after row.
// Returns false when the queue was full (nothing drawn); true otherwise.
bool fill(Bus &bus, uint8_t x, uint8_t y, uint8_t cols, uint8_t rows, uint16_t entry, uint8_t flags);
bool fill_run(Bus &bus, uint8_t x, uint8_t y, uint8_t cols, uint8_t rows, uint16_t entry, uint8_t flags);

// What fill/fill_run leave in the CPU registers (their 33 + 40 callers may use
// them): the command's map address, the queue pointer after the command, the
// high-bits byte, the flags.
struct FillRegs {
	bool queued = false;   // false: full queue or drawn at once
	bool full = false;
	uint16_t addr = 0;     // WA
	uint32_t ptr = 0;      // XIX (queued: just past the command)
	uint8_t high = 0;      // L: map address high byte & 0x98 (plane/map bits ORed into every row)
	// Drawn at once (0x200FA1 / 0x200FDB): the loop's registers at the end.
	uint16_t row = 0;      // WA: the row after the last one
	uint8_t first = 0;     // D: the first cell's offset in its row (bytes)
	uint8_t last = 0;      // E: the cell offset after the last row's last cell
	uint16_t entry = 0;    // IX: the map entry after the last cell (counted up for FILL_RUN)
};
FillRegs fill_cmd(Bus &bus, Command cmd, uint8_t x, uint8_t y, uint8_t cols, uint8_t rows, uint16_t entry,
                  uint8_t flags);

// Display command lists (0x200919): records of 14 bytes {op, flags, map
// address, cols, tiles, entry, text (u32), colours}. Opcode 8 (0x200DCD) puts
// a block of `tiles` consecutive tiles from map entry `entry` on the map at
// `addr`, `cols` per row (the queued command 8 carries cols and rows), and,
// unless the text's top byte is 0x40, fills those tiles and draws the text
// into them. panel() is opcode 8 without text: what the card list pages use.
// Returns false when the queue was full (nothing queued).
constexpr uint8_t kPanel = 8;
bool panel(Bus &bus, uint8_t flags, uint16_t addr, uint8_t cols, uint8_t tiles, uint16_t entry);
// 0x9000 + 64y + 2x: the map address of cell (x, y) as the records hold it.
inline uint16_t record_address(uint8_t x, uint8_t y) { return uint16_t(0x9000 + 64 * y + 2 * x); }

} // namespace cf2::game::display
