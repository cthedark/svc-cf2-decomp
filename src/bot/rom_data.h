// SPDX-License-Identifier: MIT
// What the bot reads from the cartridge ROM (through the CPU address space):
// the main text table (to name the message on screen) and the card records.
// Formats: docs/formats.md (Text, Cards).
#pragma once

#include "memory.h"

#include <cstdint>
#include <vector>

namespace cf2bot {

// Main text table at CPU 0x2E0000: u32 pointers indexed by text id.
class TextIndex {
public:
	void load(const Memory &mem);
	// The text id whose string contains CPU address ptr. The renderer leaves its
	// string pointer just past the last byte drawn, so a pointer equal to a string's
	// start is taken as the end of the previous string. -1 if outside the text.
	int id_at(uint32_t ptr) const;
	uint32_t start_of(int id) const;
	bool loaded() const { return !m_sorted.empty(); }

private:
	struct Entry { uint32_t ptr; int id; };
	std::vector<Entry> m_sorted;
	std::vector<uint32_t> m_ptr;
};

enum class CardKind { None, Character, Action, Reaction };

struct CardInfo {
	int number = 0;
	CardKind kind = CardKind::None;
	int bp = 0;              // printed BP (characters)
	int sp = 0;              // SP given (characters) or SP cost (action cards)
	int rarity = 0;
	int ability_effect = 0;  // record +0x22
	int ability_kind = 0;    // record +0x23: 1 = activated, 2 = passive, 3 = on entering play
	int ability_text = 0;    // record +0x24 (2000 + n), 0 = none
	int support[3] = {0, 0, 0};
};

// Card number ranges are fixed (docs/formats.md, Cards): 1-320 characters,
// 321-384 action cards, 385-424 reaction cards.
CardKind card_kind(int number);

class CardTable {
public:
	void load(const Memory &mem);
	const CardInfo &operator[](int number) const;
	bool loaded() const { return !m_cards.empty(); }

private:
	std::vector<CardInfo> m_cards;
	CardInfo m_none;
};

} // namespace cf2bot
