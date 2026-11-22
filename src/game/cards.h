// SPDX-License-Identifier: MIT
// Card database: the 0x40-byte card records in ROM (docs/formats.md, Cards).
#pragma once

#include "bus.h"

#include <cstdint>

namespace cf2::game::cards {

constexpr uint32_t kRecordTable = 0x280000;  // 425 u32 CPU pointers, card number 0-424
constexpr uint16_t kCardCount = 425;         // card 0 is an all-zero record

// Card number ranges (fixed by number; no record field tells them apart).
constexpr uint16_t kFirstSnk = 1, kLastSnk = 160;         // shown as No.S001-S160
constexpr uint16_t kFirstCapcom = 161, kLastCapcom = 320;
constexpr uint16_t kFirstAction = 321, kLastAction = 384;  // No.A001-A064
constexpr uint16_t kFirstReaction = 385, kLastReaction = 424;  // No.R001-R040

// Field offsets in a record.
enum RecordField : uint32_t {
	NAME = 0x00,          // 16 bytes, main-text encoding, 0-padded
	ABILITY_NAME = 0x10,  // 16 bytes, empty if none
	RARITY = 0x20,        // 0-4 = D, C, B, A, S
	ABILITY_EFFECT = 0x22,
	ABILITY_KIND = 0x23,  // 0 none, 1 activated, 2 passive, 3 on entering play
	ABILITY_TEXT = 0x24,  // u16 text id (2000 + n), 0 if none
	PROFILE_TEXT = 0x26,  // u16 text id (2500 + n)
	BP = 0x28,            // battle points / 100 (characters)
	SP = 0x29,            // SP value (characters) or SP cost (action cards)
	SUPPORT = 0x2A,       // 3 x u16 partner card numbers, 0 = none
	GROUP = 0x32,
};

struct Record {
	uint8_t name[16];
	uint8_t ability_name[16];
	uint8_t rarity;
	uint8_t ability_effect;
	uint8_t ability_kind;
	uint16_t ability_text;
	uint16_t profile_text;
	uint8_t bp;
	uint8_t sp;
	uint16_t support[3];
	uint8_t group;
};

// CPU address of card `card`'s record (from the pointer table).
uint32_t record_address(Bus &bus, uint16_t card);
// The same, but an empty table slot (0xFFFFFFFF) gives card 1's record.
uint32_t record_address_or_first(Bus &bus, uint16_t card);
// One field.
uint8_t rarity(Bus &bus, uint16_t card);
// The whole record.
Record load(Bus &bus, uint16_t card);

} // namespace cf2::game::cards
