// SPDX-License-Identifier: MIT
#include "game_view.h"

#include <cstdio>

namespace cf2bot {

namespace {

std::vector<int> read_pile(const Memory &mem, uint32_t at, int max)
{
	std::vector<int> v;
	const int n = mem.u16(at);
	if (n < 0 || n > max)
		return v;
	for (int i = 0; i < n; ++i)
		v.push_back(mem.u16(at + 2 + 2 * uint32_t(i)));
	return v;
}

Side read_side(const Memory &mem, uint32_t base)
{
	Side s;
	s.hp = mem.u16(base + 0x02) * 100;
	s.sp = mem.u16(base + 0x04);
	s.flags = mem.u8(base + 0x06);
	for (uint32_t i = 0; i < 3; ++i) {
		const uint32_t a = base + ram::kSlots + ram::kSlotSize * i;
		Slot &sl = s.slots[i];
		const uint16_t c = mem.u16(a);
		sl.card = (c == 0xFFFF) ? -1 : c;
		sl.bp = mem.u16(a + 0x02) * 100;
		for (uint32_t k = 0; k < 3; ++k)
			sl.support[k] = mem.u16(a + 0x04 + 2 * k);
		sl.flags_a = mem.u8(a + 0x0A);
		sl.flags_b = mem.u8(a + 0x0B);
		sl.state = mem.u8(a + 0x0C);
		sl.target = mem.u8(a + 0x0D);
	}
	s.hand = read_pile(mem, base + ram::kHand, 50);
	s.deck = read_pile(mem, base + ram::kDeck, 50);
	s.discard = read_pile(mem, base + ram::kDiscard, 50);
	return s;
}

} // namespace

GameView read_view(const Memory &mem, const TextIndex &text)
{
	GameView v;
	v.tick = mem.u16(ram::kFrameCounter);
	v.scene_task = mem.u16(ram::kTaskRoot + 6);
	if (v.scene_task >= 0x4000 && v.scene_task < 0x7000) {
		v.scene_pc = mem.u32(v.scene_task) & 0xFFFFFF;
		v.child_task = mem.u16(v.scene_task + 6);
		if (v.child_task >= 0x4000 && v.child_task < 0x7000 && mem.u8(v.scene_task + 8) != 0xFF)
			v.child_pc = mem.u32(v.child_task) & 0xFFFFFF;
		else
			v.child_task = 0;
	}
	{
		uint32_t t = ram::kTaskRoot;
		for (int k = 0; k < 32 && t >= 0x4000 && t < 0x7000; ++k) {
			const uint32_t pc = mem.u32(t) & 0xFFFFFF;
			if (v.chain_n < int(v.chain_task.size())) {
				v.chain_task[size_t(v.chain_n)] = t;
				v.chain_pc[size_t(v.chain_n)] = pc;
				++v.chain_n;
			}
			if (pc == ram::kTownMapPc)
				v.town_map = true;
			if (pc == ram::kShopListPc || pc == ram::kShopEditPc || pc == ram::kTradeListPc || pc == ram::kTradeEditPc) {
				v.shop_task = t;
				v.trade = pc == ram::kTradeListPc || pc == ram::kTradeEditPc;
				v.shop_item = mem.u8(t + 0x4F);
				v.shop_mode = mem.u8(t + 0x40);
				v.shop_card = mem.u16(t + 0x42);
				v.shop_chosen = mem.u8(t + 0x52);
			}
			if (mem.u8(t + 8) == 0xFF)
				break;
			t = mem.u16(t + 6);
		}
	}
	v.map_id = mem.u8(ram::kMapId);
	v.px = mem.u16(ram::kPlayerX);
	v.py = mem.u16(ram::kPlayerY);
	v.place_here = mem.u8(ram::kPlaceHere);
	v.text_ptr = mem.u32(ram::kTextPtr);
	v.text_id = text.id_at(v.text_ptr);
	v.menu_up = mem.u8(ram::kMenuFlags) & 1;
	v.menu_id = text.id_at(mem.u32(ram::kMenuRecord));
	v.menu_cursor = mem.u8(ram::kMenuCursor);
	v.menu_count = mem.u8(ram::kMenuCount);
	v.side = mem.u8(ram::kDuelSide);
	v.turn = mem.u8(ram::kDuelTurn);
	v.step = mem.u8(ram::kDuelStep);
	v.list_index = mem.u8(ram::kList);
	v.list_count = mem.u8(ram::kList + 1);
	v.list_row = mem.u8(ram::kList + 2);
	v.list_ptr = mem.u16(ram::kList + 4);
	v.field_cursor = mem.u8(ram::kFieldCursor);
	if (const uint16_t tc = mem.u16(ram::kTargetCursorPtr); tc >= 0x4000 && tc < 0x7000) {
		v.target_cursor = mem.u8(tc);
		v.target_mask = mem.u8(tc + 1);
	}
	for (uint32_t i = 0; i < 6; ++i)
		v.duel_raw[i] = mem.u8(ram::kFieldCursor + i);
	v.me = read_side(mem, ram::kPlayer);
	v.opp = read_side(mem, ram::kOpponent);
	return v;
}

bool GameView::duel_plausible() const
{
	return me.hp >= 0 && me.hp <= 9900 && opp.hp >= 0 && opp.hp <= 9900 && (me.hp > 0 || opp.hp > 0) &&
	       (!me.deck.empty() || !me.hand.empty());
}

std::string GameView::summary(const CardTable &cards) const
{
	(void)cards;
	char buf[512];
	auto slots = [](const Side &s) {
		std::string o;
		for (const Slot &sl : s.slots) {
			char b[48];
			if (sl.empty())
				std::snprintf(b, sizeof b, "[ -- ]");
			else
				std::snprintf(b, sizeof b, "[%d %d s%d f%02X t%02X]", sl.card, sl.bp, sl.state, sl.flags_a, sl.target);
			o += b;
		}
		return o;
	};
	auto hand = [](const Side &s) {
		std::string o;
		for (int c : s.hand)
			o += std::to_string(c) + ",";
		return o;
	};
	std::snprintf(buf, sizeof buf,
	              "pc %04X:%06X %04X:%06X txt %d menu %s%d cur %d/%d | side %d turn %d step %d list %d/%d r%d fc %d tc %d/%02X raw %02X%02X%02X%02X%02X | "
	              "me hp %d sp %d %s hand %s deck %zu | opp hp %d sp %d %s hand %zu deck %zu",
	              unsigned(scene_task), unsigned(scene_pc), unsigned(child_task), unsigned(child_pc), text_id, menu_up ? "+" : "-", menu_id, menu_cursor, menu_count, side, turn, step, list_index,
	              list_count, list_row, field_cursor, target_cursor, unsigned(target_mask), duel_raw[1], duel_raw[2], duel_raw[3], duel_raw[4], duel_raw[5],
	              me.hp, me.sp, slots(me).c_str(), hand(me).c_str(), me.deck.size(), opp.hp, opp.sp, slots(opp).c_str(),
	              opp.hand.size(), opp.deck.size());
	return buf;
}

} // namespace cf2bot
