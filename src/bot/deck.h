// SPDX-License-Identifier: MIT
// Deck building: which 50 cards to put in the deck from the cards owned. A pure
// function of the collection and the card records, unit-tested in bot_tests.cpp.
#pragma once

#include "rom_data.h"

#include <array>

namespace cf2bot {

constexpr int kCardSlots = 425;   // card numbers 1-424
constexpr int kDeckSize = 50;
using CardCounts = std::array<int, kCardSlots>;

// How much the bot wants a card in its deck (0 = never). Characters by printed
// BP + 30 x SP (the value the duel code places by), a little more for abilities
// the duel code can use; action/reaction cards only if the duel code plays them.
int deck_value(int card, const CardTable &cards);

// A deck of exactly kDeckSize cards (fewer if fewer are owned): characters first
// (about 40, the best by deck_value, every copy owned), then the action/reaction
// cards the bot plays (at most 10), then fill with the next best of anything.
CardCounts plan_deck(const CardCounts &owned, const CardTable &cards);

} // namespace cf2bot
