// SPDX-License-Identifier: MIT
// The story/duel bot: reads the game state (game_view.h) every frame and
// presses buttons to move through menus by their cursor variables, not by
// timing. See docs/notes-duel.md for the design.
#pragma once

#include "bot.h"

#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>

namespace cf2bot {

struct PolicyOptions {
	bool duel_only = false;
	std::string goal;      // stop condition: "" (run until frames end), "duel2", "shop", "trade"
	uint32_t seed = 1;     // varies the idle wait lengths, so runs can differ
	int verbose = 1;
	int max_duels = 1000;
	uint64_t after = 0;    // follow the --input script until this frame (replaying a recording)
	bool free_duels = false;  // accept the optional duels offered at places
	// Debugging: append work RAM 0x4000-0x6FFF (0x3000 bytes) per frame from
	// frame dump_from to dump_to into dump_path (the ram.bin layout of --oracle-dump).
	uint64_t dump_from = 0, dump_to = 0;
	std::string dump_path;
};

std::unique_ptr<Bot> make_policy_bot(const PolicyOptions &opt, std::FILE *log);

} // namespace cf2bot
