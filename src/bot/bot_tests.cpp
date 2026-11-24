// SPDX-License-Identifier: MIT
// ROM-free tests of the bot's decoding and decisions, on synthetic memory.
#include "deck.h"
#include "duel.h"
#include "game_view.h"
#include "menu_nav.h"
#include "rom_data.h"
#include "town.h"

#include "test.h"

#include <map>

namespace {

// Sparse little-endian memory.
struct FakeMem {
	std::map<uint32_t, uint8_t> b;
	void u8(uint32_t a, uint8_t v) { b[a] = v; }
	void u16(uint32_t a, uint16_t v) { u8(a, uint8_t(v)); u8(a + 1, uint8_t(v >> 8)); }
	void u32(uint32_t a, uint32_t v) { u16(a, uint16_t(v)); u16(a + 2, uint16_t(v >> 16)); }
	cf2bot::Memory view() const
	{
		return cf2bot::Memory([this](uint32_t a) {
			auto it = b.find(a);
			return it == b.end() ? uint8_t(0) : it->second;
		});
	}
};

cf2bot::Slot slot(int card, int bp, uint8_t state)
{
	cf2bot::Slot s;
	s.card = card;
	s.bp = bp;
	s.state = state;
	return s;
}

cf2bot::GameView field(std::array<cf2bot::Slot, 3> me, std::array<cf2bot::Slot, 3> opp, int me_hp, int opp_hp)
{
	cf2bot::GameView v;
	v.me.slots = me;
	v.opp.slots = opp;
	v.me.hp = me_hp;
	v.opp.hp = opp_hp;
	return v;
}

const cf2bot::Slot E{};  // empty slot (card -1)

} // namespace

TEST_SUITE(text_index)
{
	FakeMem m;
	for (int id = 0; id < 6250; ++id)
		m.u32(0x2E0000 + 4 * uint32_t(id), 0xFFFFFFFF);
	m.u32(0x2E0000 + 4 * 1046, 0x2E64EB);
	m.u32(0x2E0000 + 4 * 1047, 0x2E64FE);
	cf2bot::TextIndex t;
	t.load(m.view());
	CHECK_EQ(t.id_at(0x2E64EC), 1046);
	// The renderer leaves its pointer past the end: the next string's start is
	// still the previous string.
	CHECK_EQ(t.id_at(0x2E64FE), 1046);
	CHECK_EQ(t.id_at(0x2E64FF), 1047);
	CHECK_EQ(t.id_at(0x2E64EB), -1);  // nothing starts before it
	CHECK_EQ(t.id_at(0x2E64FE + 0x500), -1);
}

TEST_SUITE(view)
{
	FakeMem m;
	m.u16(0x4C40 + 0x02, 20);           // HP 2000
	m.u16(0x4C40 + 0x04, 7);            // SP
	m.u16(0x4C40 + 0x18, 16);           // slot 0: card 16
	m.u16(0x4C40 + 0x1A, 2);            // BP 200
	m.u8(0x4C40 + 0x24, 1);             // ready
	m.u16(0x4C40 + 0x30, 0xFFFF);       // slot 1 empty
	m.u16(0x4C40 + 0x48, 0xFFFF);       // slot 2 empty
	m.u16(0x4C40 + 0x60, 2);            // hand: 2 cards
	m.u16(0x4C40 + 0x62, 27);
	m.u16(0x4C40 + 0x64, 350);
	m.u16(0x4C40 + 0xC8, 44);           // deck count
	m.u16(0x4DE0 + 0x02, 10);           // opponent HP 1000
	m.u16(0x4DE0 + 0x18 + 0x18 * 2, 239);
	m.u16(0x4DE0 + 0x1A + 0x18 * 2, 1);
	m.u8(0x4DE0 + 0x24 + 0x18 * 2, 4);  // attacking
	m.u8(0x4B80, 1);
	m.u8(0x4B81, 2);
	m.u8(0x416D, 1);
	cf2bot::TextIndex t;
	const cf2bot::GameView v = cf2bot::read_view(m.view(), t);
	CHECK_EQ(v.me.hp, 2000);
	CHECK_EQ(v.me.sp, 7);
	CHECK_EQ(v.me.slots[0].card, 16);
	CHECK_EQ(v.me.slots[0].bp, 200);
	CHECK(v.me.slots[1].empty());
	CHECK_EQ(v.me.hand.size(), size_t(2));
	CHECK_EQ(v.me.hand[1], 350);
	CHECK_EQ(v.me.deck.size(), size_t(44));
	CHECK_EQ(v.opp.hp, 1000);
	CHECK(v.opp.slots[2].attacking());
	CHECK_EQ(v.side, 1);
	CHECK_EQ(v.turn, 2);
	CHECK(v.menu_up);
}

TEST_SUITE(duel_plan)
{
	using namespace cf2bot;
	// Three 100-BP attackers against one 800-BP blocker and 100 HP: at most one is
	// countered, so attacking with all three wins.
	GameView v = field({ slot(1, 100, SLOT_READY), slot(2, 100, SLOT_READY), slot(3, 100, SLOT_READY) },
	                   { slot(4, 800, SLOT_READY), E, E }, 2000, 100);
	AttackChoice c = choose_attack(v);
	CHECK(c.attackers.size() >= 2);  // two already win: one gets through
	// One 300 attacker against a ready 800 blocker at full HP: it would only die.
	v = field({ slot(1, 300, SLOT_READY), E, E }, { slot(4, 800, SLOT_READY), E, E }, 2000, 2000);
	CHECK(choose_attack(v).attackers.empty());
	// Against a frozen opponent nothing can counter: attack.
	v = field({ slot(1, 300, SLOT_READY), E, E }, { slot(4, 800, SLOT_FROZEN), E, E }, 2000, 2000);
	CHECK_EQ(choose_attack(v).attackers.size(), size_t(1));
	// A just-played character cannot attack.
	v = field({ slot(1, 900, SLOT_NEW), E, E }, { E, E, E }, 2000, 2000);
	CHECK(choose_attack(v).attackers.empty());
	// Battle arithmetic: each side takes the other's BP; united attacks penetrate.
	BattleResult r = resolve(200, false, 100);
	CHECK_EQ(r.hp_damage, 0);
	CHECK(r.blocker_ko);
	CHECK(!r.attacker_ko);
	CHECK_EQ(r.attacker_loss, 100);
	r = resolve(1000, true, 400);
	CHECK_EQ(r.hp_damage, 600);
	r = resolve(500, false, -1);
	CHECK_EQ(r.hp_damage, 500);
	// Three 700s against one 1500 blocker: alone or in pairs they only die; all three
	// united (10 SP) KO it and 600 gets through. With 9 SP that option is not there.
	v = field({ slot(1, 700, SLOT_READY), slot(2, 700, SLOT_READY), slot(3, 700, SLOT_READY) },
	          { slot(4, 1500, SLOT_READY), E, E }, 2000, 3000);
	v.me.sp = 10;
	c = choose_attack(v);
	CHECK(c.united);
	CHECK_EQ(c.attackers.size(), size_t(3));
	v.me.sp = 9;
	CHECK(choose_attack(v).attackers.size() < 3 || !choose_attack(v).united);
}

TEST_SUITE(counter)
{
	using namespace cf2bot;
	// A 300 attacker: counter with a character that beats it and survives (900 or
	// 400; never the 200 that would die).
	GameView v = field({ slot(1, 900, SLOT_READY), slot(2, 400, SLOT_READY), slot(3, 200, SLOT_READY) },
	                   { slot(4, 300, SLOT_ATTACKING), E, E }, 2000, 2000);
	std::vector<CounterPlan> p = plan_counters(v, CardTable{});
	CHECK_EQ(p.size(), size_t(1));
	CHECK_EQ(p[0].attacker, 0);
	CHECK(p[0].counter == 0 || p[0].counter == 1);
	// Frozen characters cannot counter; a lethal attack must be blocked by anyone.
	v = field({ slot(1, 900, SLOT_FROZEN), slot(2, 100, SLOT_READY), E }, { slot(4, 800, SLOT_ATTACKING), E, E }, 500,
	          2000);
	p = plan_counters(v, CardTable{});
	CHECK_EQ(p[0].counter, 1);
	// A united attack is one group.
	v = field({ slot(1, 900, SLOT_READY), E, E }, { slot(4, 300, 6), slot(5, 300, 5), E }, 2000, 2000);
	p = plan_counters(v, CardTable{});
	CHECK_EQ(p.size(), size_t(1));
	CHECK_EQ(p[0].counter, 0);
}

TEST_SUITE(menu_nav)
{
	using namespace cf2bot;
	// The battle menu's record: 3 x 2 grid, wrapping (ROM 0x0E70E6 layout).
	FakeMem m;
	const uint8_t rec[] = {
		1, 0, 3, 3, 2, 1, 0x60, 0x0B,  7, 0, 4, 4, 0, 2, 0x60, 0x0B, 14, 0, 5, 5, 1, 0, 0x60, 0x0B,
		1, 1, 0, 0, 5, 4, 0x60, 0x0B,  7, 1, 1, 1, 3, 5, 0x60, 0x0B, 14, 1, 2, 2, 4, 3, 0x60, 0x0B, 0,
	};
	for (uint32_t i = 0; i < sizeof rec; ++i)
		m.u8(0x2E70E6 + i, rec[i]);
	const auto items = read_menu_items(m.view(), 0x2E70E6);
	CHECK_EQ(items.size(), size_t(6));
	CHECK_EQ(menu_step(items, 0, 5), uint8_t(0x01));  // up (or down) first: rows wrap
	CHECK_EQ(menu_step(items, 0, 1), uint8_t(0x08));  // right
	CHECK_EQ(menu_step(items, 0, 2), uint8_t(0x04));  // left wraps to the third column
	CHECK_EQ(menu_step(items, 3, 3), uint8_t(0));
	CHECK_EQ(ring_step(0, 2, 3, 0x08, 0x04), uint8_t(0x04));
	CHECK_EQ(ring_step(0, 1, 3, 0x08, 0x04), uint8_t(0x08));

	// Text 5031's layout: two choices, the prompt item (x = 0), then 用はない.
	// read_menu_items stops at the prompt; read_menu_record reads all 4 items.
	FakeMem p;
	const uint8_t rec2[] = {
		1, 1, 3, 3, 1, 1, 0x60, 0x0B,  10, 1, 1, 1, 0, 0, 0x60, 0x0B,
		0, 0, 4, 4, 4, 4, 0x60, 0x0B,  1, 2, 0, 0, 1, 1, 0x60, 0x0B, 0,
	};
	for (uint32_t i = 0; i < sizeof rec2; ++i)
		p.u8(0x2E8000 + i, rec2[i]);
	CHECK_EQ(read_menu_items(p.view(), 0x2E8000).size(), size_t(2));
	const auto all = read_menu_record(p.view(), 0x2E8000, 4);
	CHECK_EQ(all.size(), size_t(4));
	CHECK_EQ(all[3].x, 1);
	CHECK_EQ(menu_step(all, 0, 3), uint8_t(0x01));  // up from ハルナと対戦 reaches 用はない
	CHECK(read_menu_record(p.view(), 0x2E8000, 9).empty());  // past the record's end
}

TEST_SUITE(reaction)
{
	using namespace cf2bot;
	// A 1000-BP attacker; our best counter has 800. ロボットパンチ (387, 300 damage)
	// on the attacker lets the 800 beat it: play it.
	CardTable cards;
	GameView v = field({ slot(1, 800, SLOT_READY), E, E }, { slot(4, 1000, SLOT_ATTACKING), E, E }, 2000, 2000);
	v.me.hand = { 387 };
	v.me.sp = 20;
	ReactionPlan rp = plan_reaction(v, cards, {});
	CHECK_EQ(rp.card, 387);
	CHECK_EQ(rp.target, 3);
	// Our 1100 already beats it: keep the card.
	v.me.slots[0].bp = 1100;
	CHECK_EQ(plan_reaction(v, cards, {}).card, 0);
	// 300 damage cannot bring 1000 below 600: keep it too.
	v.me.slots[0].bp = 600;
	CHECK_EQ(plan_reaction(v, cards, {}).card, 0);
	// Cハンティング (393) KOs every attacker of 800 BP or more: first choice against
	// the 1000-BP attacker, not against a 700-BP one.
	v.me.hand = { 387, 393 };
	CHECK_EQ(plan_reaction(v, cards, {}).card, 393);
	v.opp.slots[0].bp = 700;
	CHECK(!reaction_no_target_useful(393, v));
	// Field clearers: セラフィックW (338, KO all of 500+ BP) against 1500 + 1000 with
	// our single 600 on the field gains 2500 - 600 plus two KOs net of one.
	GameView f = field({ slot(1, 600, SLOT_READY), E, E },
	                   { slot(4, 1500, SLOT_READY), slot(5, 1000, SLOT_READY), slot(6, 300, SLOT_READY) }, 2000, 2000);
	CHECK_EQ(field_effect_gain(338, f), 2500 + 2 * 250 - (600 + 250));
	// メガクラッシュ (333, 500 damage to all) KOs our 600? No: 600 > 500.
	CHECK_EQ(field_effect_gain(333, f), (500 + 500 + 300 + 250) - 500);
	CHECK_EQ(field_effect_gain(332, f), 0);
}

TEST_SUITE(town_walker)
{
	using namespace cf2bot;
	// A road graph: (0,0) -right-> (8,0) -down-> (8,8); everything else blocked.
	auto move = [](int x, int y, int d) -> std::pair<int, int> {
		if (x == 0 && y == 0 && d == 3) return { 8, 0 };
		if (x == 8 && y == 0 && d == 2) return { 0, 0 };
		if (x == 8 && y == 0 && d == 1) return { 8, 8 };
		if (x == 8 && y == 8 && d == 0) return { 8, 0 };
		return { x, y };
	};
	Place target;
	target.x0 = target.x1 = 8;
	target.y0 = target.y1 = 8;
	TownWalker w;
	int x = 0, y = 0, steps = 0;
	while (steps < 40) {
		const int d = w.next(x, y, target);
		if (d < 0)
			break;
		std::tie(x, y) = move(x, y, d);
		++steps;
	}
	CHECK(target.contains(x, y));
	CHECK(steps < 20);
	// Once learned, the way back and forth is walked without trying again.
	Place home;
	home.x0 = home.x1 = 0;
	home.y0 = home.y1 = 0;
	int back = 0;
	for (int d; (d = w.next(x, y, home)) >= 0 && back < 10; ++back)
		std::tie(x, y) = move(x, y, d);
	CHECK(home.contains(x, y));
	CHECK(back <= 4);
}

TEST_SUITE(deck_plan)
{
	using namespace cf2bot;
	// Card records at 0x281000 + 0x40 * n: BP / 100 at +0x28, SP at +0x29.
	FakeMem m;
	for (int n = 0; n < 425; ++n)
		m.u32(0x280000 + 4 * uint32_t(n), 0x281000 + 0x40 * uint32_t(n));
	auto card = [&](int n, int bp, int sp) {
		m.u8(0x281000 + 0x40 * uint32_t(n) + 0x28, uint8_t(bp / 100));
		m.u8(0x281000 + 0x40 * uint32_t(n) + 0x29, uint8_t(sp));
	};
	CardCounts owned{};
	// 30 weak characters x2 (60 copies), 5 strong ones x2, two known action cards, one unknown.
	for (int n = 1; n <= 30; ++n) {
		card(n, 200, 2);
		owned[size_t(n)] = 2;
	}
	for (int n = 100; n < 105; ++n) {
		card(n, 700, 3);
		owned[size_t(n)] = 2;
	}
	card(334, 0, 6);
	owned[334] = 2;
	owned[344] = 1;
	owned[360] = 2;  // an action card the bot does not play
	CardTable cards;
	cards.load(m.view());
	const CardCounts d = plan_deck(owned, cards);
	int total = 0, chars = 0;
	for (int n = 1; n < kCardSlots; ++n) {
		CHECK(d[size_t(n)] <= owned[size_t(n)]);
		total += d[size_t(n)];
		if (n <= 320)
			chars += d[size_t(n)];
	}
	CHECK_EQ(total, 50);
	CHECK_EQ(chars, 47);       // 40, then 7 more to fill: the unknown card comes last
	CHECK_EQ(d[100], 2);       // the strong characters are all in
	CHECK_EQ(d[104], 2);
	CHECK_EQ(d[334], 2);       // known action cards are in
	CHECK_EQ(d[344], 1);
	CHECK_EQ(d[360], 0);
	// Too few cards: everything owned goes in.
	CardCounts few{};
	few[1] = 2;
	few[360] = 1;
	const CardCounts f = plan_deck(few, cards);
	CHECK_EQ(f[1], 2);
	CHECK_EQ(f[360], 1);
}

TEST_SUITE(ability)
{
	using namespace cf2bot;
	// Card 74: 400 BP, ■ effect 1 (300 damage to itself and one character); card 5: 600
	// BP, no ability. Records as in deck_plan (+0x22 effect, +0x23 kind, +0x28 BP / 100).
	FakeMem m;
	for (int n = 0; n < 425; ++n)
		m.u32(0x280000 + 4 * uint32_t(n), 0x281000 + 0x40 * uint32_t(n));
	m.u8(0x281000 + 0x40 * 74 + 0x22, 1);
	m.u8(0x281000 + 0x40 * 74 + 0x23, 1);
	m.u8(0x281000 + 0x40 * 74 + 0x28, 4);
	m.u8(0x281000 + 0x40 * 5 + 0x28, 6);
	CardTable cards;
	cards.load(m.view());
	// A 300-BP opponent character: the ability KOs it and ours keeps 100.
	GameView v = field({ slot(5, 600, SLOT_READY), slot(74, 400, SLOT_READY), E },
	                   { slot(9, 800, SLOT_READY), slot(8, 300, SLOT_READY), E }, 2000, 2000);
	AbilityUse u = choose_ability(v, cards, TurnMemory{});
	CHECK_EQ(u.slot, 1);
	CHECK_EQ(u.target, 4);
	// Nothing it can KO: not used. A just-played user cannot use it either.
	v.opp.slots[1].bp = 500;
	CHECK_EQ(choose_ability(v, cards, TurnMemory{}).slot, -1);
	v.opp.slots[1].bp = 300;
	v.me.slots[1].state = SLOT_NEW;
	CHECK_EQ(choose_ability(v, cards, TurnMemory{}).slot, -1);
}

TEST_SUITE(stall)
{
	using namespace cf2bot;
	// Cards 60, 4, 148: our damaged field (100 BP each); card 19: 1500 BP in the hand.
	FakeMem m;
	for (int n = 0; n < 425; ++n)
		m.u32(0x280000 + 4 * uint32_t(n), 0x281000 + 0x40 * uint32_t(n));
	m.u8(0x281000 + 0x40 * 19 + 0x28, 15);
	m.u8(0x281000 + 0x40 * 60 + 0x28, 5);
	CardTable cards;
	cards.load(m.view());
	GameView v = field({ slot(60, 100, SLOT_READY), slot(4, 200, SLOT_READY), slot(148, 100, SLOT_FROZEN) },
	                   { slot(164, 900, SLOT_READY), slot(209, 900, SLOT_READY), slot(222, 1000, SLOT_READY) },
	                   3000, 3000);
	v.me.hand = { 19 };
	TurnMemory mem;
	mem.stall_turns = 2;
	CHECK_EQ(stall_breaker(v, cards, mem), 0);  // the weakest that can attack
	CHECK_EQ(next_own_action(v, cards, mem).kind, OwnAction::Attack);
	mem.stall_turns = 1;  // not yet
	CHECK_EQ(stall_breaker(v, cards, mem), -1);
	CHECK_EQ(next_own_action(v, cards, mem).kind, OwnAction::EndTurn);
	mem.stall_turns = 3;
	v.me.slots[2] = E;  // a free slot: play the card instead
	CHECK_EQ(stall_breaker(v, cards, mem), -1);
	v.me.slots[2] = slot(148, 100, SLOT_READY);
	v.me.hand = { 4 };  // nothing 300 BP stronger to bring in (card 4: 0 BP here)
	CHECK_EQ(stall_breaker(v, cards, mem), -1);
}

TEST_SUITE(ability_self)
{
	using namespace cf2bot;
	// Card 116: 400 BP, ■ effect 17 (discard the hand, 100 damage per card to every
	// other character); card 101: 700 BP, effect 44 (KO itself, 100 HP per hand card).
	FakeMem m;
	for (int n = 0; n < 425; ++n)
		m.u32(0x280000 + 4 * uint32_t(n), 0x281000 + 0x40 * uint32_t(n));
	m.u8(0x281000 + 0x40 * 116 + 0x22, 17);
	m.u8(0x281000 + 0x40 * 116 + 0x23, 1);
	m.u8(0x281000 + 0x40 * 116 + 0x28, 4);
	m.u8(0x281000 + 0x40 * 101 + 0x22, 44);
	m.u8(0x281000 + 0x40 * 101 + 0x23, 1);
	m.u8(0x281000 + 0x40 * 101 + 0x28, 7);
	CardTable cards;
	cards.load(m.view());
	// Three cards in hand: 300 damage KOs two 300-BP opponents and hurts a 900.
	GameView v = field({ slot(116, 400, SLOT_READY), E, E },
	                   { slot(8, 300, SLOT_READY), slot(9, 300, SLOT_READY), slot(10, 900, SLOT_READY) }, 2000, 2000);
	v.me.hand = { 321, 322, 323 };
	AbilityUse u = choose_ability(v, cards, TurnMemory{});
	CHECK_EQ(u.slot, 0);
	CHECK_EQ(u.target, -1);
	// Our own field would take as much: not used.
	v.me.slots[1] = slot(11, 300, SLOT_READY);
	v.me.slots[2] = slot(12, 300, SLOT_READY);
	CHECK_EQ(choose_ability(v, cards, TurnMemory{}).slot, -1);
	// ふしちょう: low HP and a big hand.
	v = field({ slot(101, 700, SLOT_READY), E, E }, { slot(8, 900, SLOT_READY), E, E }, 800, 2000);
	v.me.hand = { 321, 322, 323, 324, 325, 326 };
	CHECK_EQ(choose_ability(v, cards, TurnMemory{}).slot, 0);
	v.me.hp = 2500;
	CHECK_EQ(choose_ability(v, cards, TurnMemory{}).slot, -1);
	// ダブルKO: our 100-BP character for their 1200.
	v = field({ slot(5, 100, SLOT_FROZEN), slot(6, 700, SLOT_READY), E },
	          { slot(8, 1200, SLOT_READY), slot(9, 500, SLOT_READY), E }, 2000, 2000);
	v.me.hand = { 337 };
	OwnAction a = next_own_action(v, cards, TurnMemory{});
	CHECK_EQ(a.kind, OwnAction::UseAction);
	CHECK_EQ(a.card, 337);
	CHECK_EQ(a.target, 0);
	CHECK_EQ(a.target2, 3);
}
