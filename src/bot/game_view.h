// SPDX-License-Identifier: MIT
// The game state the bot perceives, decoded from work RAM each frame. The RAM
// map and the evidence for each field are in docs/formats.md ("Duel state
// (RAM)") and docs/notes-duel.md.
#pragma once

#include "memory.h"
#include "rom_data.h"
#include "town.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace cf2bot {

namespace ram {
constexpr uint32_t kFrameCounter = 0x4FFA;  // u16, the main loop's tick
constexpr uint32_t kTaskRoot = 0x4000;      // first task record (walker at 0x200158)
constexpr uint32_t kTextPtr = 0x4110;       // u32, renderer's string pointer (left past the last byte drawn)
constexpr uint32_t kMenuCount = 0x4168;
constexpr uint32_t kMenuCursor = 0x416A;
constexpr uint32_t kMenuFlags = 0x416D;     // bit 0: a menu is up
constexpr uint32_t kMenuRecord = 0x4174;    // u32, menu record (item list) pointer
constexpr uint32_t kDuelSide = 0x4B80;      // 0 = player's turn, 1 = opponent's
constexpr uint32_t kDuelTurn = 0x4B81;
constexpr uint32_t kDuelStep = 0x4B82;
constexpr uint32_t kList = 0x4B94;          // card list widget: index, count, row, -, u16 list pointer
constexpr uint32_t kFieldCursor = 0x4B9A;   // 0-2 own slots, 3-5 opponent's (of the side in 0x4B80)
constexpr uint32_t kTargetCursorPtr = 0x4C30; // u16 pointer to the card-target cursor record
constexpr uint32_t kDuelSceneTask = 0x4380; // task record running a duel (second in the chain)
constexpr uint32_t kShopListPc = 0x24BF53, kShopEditPc = 0x24BF74;
constexpr uint32_t kTradeListPc = 0x24BAD8, kTradeEditPc = 0x24BAF9;
constexpr uint32_t kPlayer = 0x4C40;
constexpr uint32_t kOpponent = 0x4DE0;
constexpr uint32_t kPlayerSize = 0x1A0;
constexpr uint32_t kSlots = 0x18, kSlotSize = 0x18;
constexpr uint32_t kHand = 0x60, kDeck = 0xC8, kDiscard = 0x130;
} // namespace ram

// Field slot state (slot +0x0C), from the attack command's state table at 0x216BB0
// and the messages it shows (docs/notes-duel.md).
enum SlotState : uint8_t {
	SLOT_READY = 1, SLOT_FROZEN = 2, SLOT_NEW = 3,
	// 4-7: selected to attack this battle; 8: countering
	SLOT_ATTACKING = 4, SLOT_COUNTER = 8,
};

struct Slot {
	int card = -1;     // -1 = empty
	int bp = 0;        // current BP (printed BP minus damage, plus boosts)
	uint8_t state = 0;
	uint8_t flags_a = 0, flags_b = 0, target = 0xFF;
	std::array<int, 3> support{};  // supporting cards (+0x04)
	bool empty() const { return card < 0; }
	bool attacking() const { return state >= 4 && state <= 7; }
};

struct Side {
	int hp = 0;            // in points (RAM holds hundreds)
	int sp = 0;
	uint8_t flags = 0;     // +0x06
	std::array<Slot, 3> slots;
	std::vector<int> hand, deck, discard;
};

struct GameView {
	uint16_t tick = 0;
	// Task chain (from 0x4000, +6 = next task, +0 = continuation): the second task
	// is the scene task that runs the current screen (title, story, duel...); its
	// continuation is the code waiting this frame.
	uint32_t scene_task = 0, scene_pc = 0;
	// The third task (a parent scene task waits at 0x208020 while its child, the
	// third task, runs the screen: the town map, for example).
	uint32_t child_task = 0, child_pc = 0;
	// Town map: a task in the chain waits at 0x20927C while the map is up.
	bool town_map = false;
	// The whole task chain from 0x4000: record address and continuation of each task.
	// Menus outside the story keep their cursor at task record +0x38 (main menu
	// 0x4438, card menu 0x43B8; docs/notes-duel.md, wave 5).
	int chain_n = 0;
	std::array<uint32_t, 16> chain_task{}, chain_pc{};
	// The task waiting at continuation pc (0 if none).
	uint32_t task_at(uint32_t pc) const
	{
		for (int i = 0; i < chain_n; ++i)
			if (chain_pc[size_t(i)] == pc)
				return chain_task[size_t(i)];
		return 0;
	}
	// The deepest task (last in the chain), which usually has the input.
	uint32_t last_pc() const { return chain_n ? chain_pc[size_t(chain_n - 1)] : 0; }
	// Card shop "give" list: the task waiting at 0x24BF53 (list) or 0x24BF74
	// (editing one card's count); 0 if none. Its record: +0x40 mode (1 list, 2
	// edit), +0x42 card under the cursor, +0x4F cursor row, +0x52 cards chosen so
	// far (3 are needed; code 0x24BF91). LEFT/RIGHT change a card's count
	// (0x252E81: count at 0x510E + card, at most the number owned at 0x64F6 + card).
	uint32_t shop_task = 0;
	bool trade = false;  // the trade machine's CHANGER list (0x24BAD8 / 0x24BAF9), same record
	int shop_mode = 0, shop_item = 0, shop_card = 0, shop_chosen = 0;
	int map_id = 0, px = 0, py = 0, place_here = 0xFF;
	uint32_t text_ptr = 0;
	int text_id = -1;
	bool menu_up = false;
	int menu_id = -1;     // text id of the menu record
	int menu_cursor = 0;
	int menu_count = 0;
	// Duel (meaningful while a duel is running).
	int side = 0, turn = 0, step = 0;
	int list_index = 0, list_count = 0, list_row = 0;
	uint16_t list_ptr = 0;
	int field_cursor = 0;
	// Target cursor of action/reaction cards: the 2-byte cursor record {index,
	// valid mask} that (0x4C30) points at (code 0x223C3E); -1 if none.
	int target_cursor = -1, target_mask = 0;
	std::array<uint8_t, 6> duel_raw{};  // 0x4B9A-0x4B9F
	Side me, opp;

	// One-line summary for logs.
	std::string summary(const CardTable &cards) const;
	// True if the duel structures look live (sane HP and counts).
	bool duel_plausible() const;
};

GameView read_view(const Memory &mem, const TextIndex &text);

} // namespace cf2bot
