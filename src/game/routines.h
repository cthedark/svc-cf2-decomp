// SPDX-License-Identifier: MIT
// The table of ROM routines that have a readable C++ replacement.
//
// Each entry names the ROM routine's address, a short name, the group it belongs
// to (used by the --game flag), the register shim that runs the readable code,
// and the register bits the ROM routine leaves changed that no caller reads.
// Nothing here runs by default: the recompiled game uses the generated code
// unless a runtime is told to use a routine (cf2rt::use_game_code, CF2_GAME).
#pragma once

#include "bus.h"
#include "regs.h"

#include <cstdint>
#include <string>
#include <vector>

namespace cf2::game {

struct Routine {
	uint32_t addr;        // CPU address of the ROM routine's entry
	const char *name;     // e.g. "text.string_address"
	const char *group;    // "text", "card"
	// Runs the readable code with the ROM routine's register convention: `r`
	// holds the registers at the routine's first instruction and is left as the
	// routine leaves them just before its final RET.
	void (*run)(Regs &r, Bus &bus);
	RegMask unused;       // left different from the ROM routine; no caller reads these
	const char *summary;  // one line, for listings
	// Part of `unused` that cf2-gamecheck --poison leaves alone: bits some ROM
	// code later stores without using them (a dead store, so the RAM byte would
	// differ without changing the game). Each use is explained in notes-game.md.
	RegMask dead_store{};
};

const std::vector<Routine> &routines();
const Routine *find_routine(uint32_t addr);

// The parts of the table, by source file (routines.cpp holds text and card).
const std::vector<Routine> &dialogue_routines();  // routines_dialogue.cpp
const std::vector<Routine> &screen_routines();    // routines_screens.cpp

// Selects routines by a comma-separated list of "all", group names, routine
// names or hex addresses (with or without 0x). Returns false with a message
// for an unknown item.
bool select_routines(const std::string &list, std::vector<const Routine *> &out, std::string *err);

// Runs the readable routine for ROM address `addr` with the registers a call
// would pass (no stack push: `r` goes in and comes out as after the RET), for
// readable routines whose ROM version calls another one and whose callers read
// the registers it leaves.
void call_routine(uint32_t addr, Regs &r, Bus &bus);

} // namespace cf2::game
