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
	int free_duels = 0;    // accept up to this many of the optional duels offered at places
	// Rebuild the deck (town map OPTION MENU -> CARD MENU -> deck 1) after every duel
	// won and every card got in a shop, from all cards owned (deck.h).
	bool build_deck = false;
	// Save the game (town map OPTION MENU -> SAVE) on the map after every duel won
	// and every card got in a shop or the trade machine; save_at: also the first
	// time the map is up at or after this frame.
	bool save = false;
	uint64_t save_at = 0;
	// Ask Zett for support hints (club room) whenever offered, showing every card the
	// hint list offers once (texts 3200-3552).
	bool hints = false;
	// After a story duel lost: back to the main menu (saving on the way), free battles
	// until this many are won (at most 3 x grind + 2 tried), then the story again.
	int grind = 0;
	// Free battle opponent: UP this many times in the opponent list before A (0 =
	// the first opponent, Haruna; the list wraps to the opponents met last).
	int free_up = 0;
	int free_min = 0;  // with free_up: skip list positions (cursor values) below this
	// After each deck build, view every owned card in the card album (both pages).
	bool album = false;
	// Build the deck at the first town map, before any milestone (needs deck=1).
	bool build_now = false;
	// Trade machine: put cards in this many times per run (8 D cards each, never a
	// card the deck plan uses).
	int trades = 1;
	// Kido's want list: also take B/A cards when enough spare cards of that rarity or
	// higher are owned to pay for them (three each).
	bool shop_any = false;
	// After every this many duels won (0 = never), the trade machine and Kido's shop
	// may be used again, and the next town walk goes to the trade machine first.
	int retrade = 0;
	// Debugging: append work RAM 0x4000-0x6FFF (0x3000 bytes) per frame from
	// frame dump_from to dump_to into dump_path (the ram.bin layout of --oracle-dump).
	uint64_t dump_from = 0, dump_to = 0;
	std::string dump_path;
};

std::unique_ptr<Bot> make_policy_bot(const PolicyOptions &opt, std::FILE *log);

} // namespace cf2bot
