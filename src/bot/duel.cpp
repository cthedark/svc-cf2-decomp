// SPDX-License-Identifier: MIT
#include "duel.h"

#include <algorithm>
#include <numeric>

namespace cf2bot {

namespace {

// Action cards by number (card texts in work/cards.txt; costs from the records).
enum : int {
	AC_FIGHT = 321,         // unfreeze all own characters
	AC_DENKOU = 322,        // own characters do not freeze when attacking this turn
	AC_SHURYUDAN = 332,     // 300 damage to the opponent
	AC_KUNIUMI = 334,       // 500 damage to the opponent
	AC_INORI = 342,         // gain 500 HP
	AC_KIAI = 344,          // gain 5 SP
	AC_MANEKINEKO = 348,    // draw 2
	AC_SHOWTIME = 352,      // own characters +200 BP
	AC_ENGOKOUGEKI = 381,   // 100 damage to the opponent
	AC_ENGOSHAGEKI = 329,   // 300 damage to one character (target)
	AC_DOUBLE_KO = 337,     // KO one own and one opponent character (two targets)
	AC_KAKUSEI = 350,       // one character +300 BP (target)
	RE_SHIKKARI = 385,      // unfreeze all own characters
	RE_ROBOT_PUNCH = 387,   // 300 damage to one character (target)
	RE_SEIEN = 394,         // gain 500 HP
	RE_VACANCE = 399,       // one character +300 BP (target)
	AC_MEGACRUSH = 333,     // 500 damage to every character
	AC_SERAPHIC = 338,      // KO every character of 500 BP or more
	AC_MESSATSU = 340,      // KO every character
	AC_HIME = 375,          // every character's BP becomes 200
	RE_GPHANTOM = 392,      // KO one character of a united attack (target)
	RE_CHUNTING = 393,      // KO every attacker of 800 BP or more
};
// A field clearer is played when it takes at least this much more (BP + KO bonus)
// from the opponent's field than from ours.
constexpr int kClearGain = 700;

// ■ ability effects (card record +0x22 with kind 1; texts 2000 + card): the ones
// choose_ability plays. The first three target one opponent character; the others
// take no target (wave 10).
enum : int {
	kEffDamage300Both = 1,  // もえろ!しんご (card 74): 300 damage to this and a character
	kEffDamage500Both = 2,  // らいこうけん (card 62): 500 damage to this and a character
	kEffKoBoth = 3,         // Sダイナマイト (card 233): KO this and a character
	kEffDiscardDamageAll = 17,  // Eチェイサー (card 116): discard the hand, 100 damage per card to every other character
	kEffDiscardRedraw = 29,     // へんげのじゅつ (card 4): discard the hand, draw one more than discarded
	kEffKoSelfHeal = 44,        // ふしちょう (card 101): KO this, 100 HP per hand card
};

// SP a united attack needs (help text 3109): 5 for two, 10 for three.
constexpr int kUnitedSp2 = 5;
constexpr int kUnitedSp3 = 10;
// Scoring: a KO is worth this much on top of the BP lost; the opponent's possible
// damage next turn counts this percentage of its value.
constexpr int kKoValue = 250;
constexpr int kExposureWeight = 60;

int count_own(const Side &s, bool (*pred)(const Slot &))
{
	int n = 0;
	for (const Slot &sl : s.slots)
		if (!sl.empty() && pred(sl))
			++n;
	return n;
}

bool in_play(const Slot &s) { return !s.empty(); }
bool frozen(const Slot &s) { return s.state == SLOT_FROZEN; }

int place_value(const CardInfo &c)
{
	return c.bp + 30 * c.sp;
}

bool placed_this_turn(const Side &me)
{
	for (const Slot &s : me.slots)
		if (!s.empty() && s.state == SLOT_NEW)
			return true;
	return false;
}

} // namespace

bool can_counter(const Slot &s)
{
	return !s.empty() && s.state != SLOT_FROZEN && s.bp > 0;
}

bool can_attack(const Slot &s)
{
	return !s.empty() && s.state == SLOT_READY && s.bp > 0;
}

bool action_card_useful(int card, const GameView &v, const CardTable &cards)
{
	const CardInfo &c = cards[card];
	if (c.kind != CardKind::Action || c.sp > v.me.sp)
		return false;
	switch (card) {
	case AC_KIAI:
		// SP piles up unused against strong opponents (12-28 SP, waves 6-7).
		return v.me.sp < 8;
	case AC_SHURYUDAN:
	case AC_KUNIUMI:
	case AC_ENGOKOUGEKI:
		return v.opp.hp > 0;
	case AC_INORI:
		return v.me.hp <= 1500 || (v.me.sp >= 12 && v.me.hp <= 2500);
	case AC_MANEKINEKO:
		return v.me.hand.size() <= 4 && v.me.deck.size() > 6;
	case AC_SHOWTIME:
		return count_own(v.me, in_play) >= 2;
	case AC_FIGHT:
		return count_own(v.me, frozen) >= 1;
	case AC_DENKOU:
		// Attackers stay unfrozen: worth it when we attack with two or more.
		return choose_attack(v).attackers.size() >= 2;
	case AC_SERAPHIC:
	case AC_MEGACRUSH:
	case AC_MESSATSU:
	case AC_HIME:
		// Field clearers: worth it when they take clearly more from the opponent.
		return field_effect_gain(card, v) >= kClearGain;
	default:
		return false;
	}
}

int field_effect_gain(int card, const GameView &v)
{
	// BP (plus a KO bonus) the effect takes from one side's field.
	auto loss = [card](const Side &s) {
		int sum = 0;
		for (const Slot &sl : s.slots) {
			if (sl.empty() || sl.bp <= 0)
				continue;
			switch (card) {
			case AC_SERAPHIC:  // KO every character of 500 BP or more
				if (sl.bp >= 500)
					sum += sl.bp + kKoValue;
				break;
			case AC_MEGACRUSH:  // 500 damage to every character
				sum += std::min(sl.bp, 500) + (sl.bp <= 500 ? kKoValue : 0);
				break;
			case AC_MESSATSU:  // KO every character
				sum += sl.bp + kKoValue;
				break;
			case AC_HIME:  // every character's BP becomes 200
				sum += sl.bp - 200;
				break;
			default:
				break;
			}
		}
		return sum;
	};
	switch (card) {
	case AC_SERAPHIC:
	case AC_MEGACRUSH:
	case AC_MESSATSU:
	case AC_HIME:
		return loss(v.opp) - loss(v.me);
	default:
		return 0;
	}
}

bool reaction_no_target_useful(int card, const GameView &v)
{
	switch (card) {
	case RE_CHUNTING: {
		// KO every attacker of 800 BP or more.
		for (const Slot &s : v.opp.slots)
			if (!s.empty() && s.attacking() && s.bp >= 800)
				return true;
		return false;
	}
	default:
		return false;
	}
}

AbilityUse choose_ability(const GameView &v, const CardTable &cards, const TurnMemory &mem)
{
	AbilityUse best;
	int best_gain = 0;
	for (int i = 0; i < 3; ++i) {
		const Slot &s = v.me.slots[size_t(i)];
		if (!can_attack(s) || mem.failed_cards.count(s.card))
			continue;
		const CardInfo &c = cards[s.card];
		if (c.kind != CardKind::Character || c.ability_kind != 1)
			continue;
		const int hand = int(v.me.hand.size());
		int self_gain = 0;  // abilities without a target
		switch (c.ability_effect) {
		case kEffDiscardDamageAll: {
			// 100 x hand damage to every character but this one; the hand is lost
			// (counted at 80 a card).
			const int dmg = 100 * hand;
			int g = -80 * hand;
			for (int side = 0; side < 2; ++side)
				for (int j = 0; j < 3; ++j) {
					const Slot &o = (side ? v.opp : v.me).slots[size_t(j)];
					if (o.empty() || (side == 0 && j == i))
						continue;
					const int took = std::min(o.bp, dmg) + (o.bp <= dmg ? kKoValue : 0);
					g += side ? took : -took;
				}
			if (g >= 600)
				self_gain = g;
			break;
		}
		case kEffKoSelfHeal:
			// Low on HP with a big hand: 100 HP a card for this character.
			if (v.me.hp <= 1200 && hand >= 4)
				self_gain = 100 * hand * std::clamp(60 + 80 * (2000 - v.me.hp) / 2000, 60, 140) / 100 - s.bp - kKoValue + 400;
			break;
		case kEffDiscardRedraw: {
			// A hand with no character worth playing: draw a new one, one card more.
			int best = 0;
			for (int h : v.me.hand)
				if (cards[h].kind == CardKind::Character)
					best = std::max(best, int(cards[h].bp));
			if (hand >= 2 && best < 600)
				self_gain = 100 + 50 * hand;
			break;
		}
		default:
			break;
		}
		if (self_gain > best_gain) {
			best_gain = self_gain;
			best.slot = i;
			best.target = -1;
		}
		for (int j = 0; j < 3; ++j) {
			const Slot &o = v.opp.slots[size_t(j)];
			if (o.empty())
				continue;
			int gain = 0;
			switch (c.ability_effect) {
			case kEffKoBoth:
				// Sダイナマイト: this character and the target are KO'd; worth it on a
				// character clearly stronger than this one.
				if (o.bp >= s.bp + 300)
					gain = o.bp - s.bp;
				break;
			case kEffDamage300Both:
				// もえろ!しんご: 300 damage to this character and the target; worth it
				// when it KOs the target and this one survives.
				if (o.bp <= 300 && s.bp > 300)
					gain = o.bp + kKoValue - 300;
				break;
			case kEffDamage500Both:
				if (o.bp <= 500 && s.bp > 500)
					gain = o.bp + kKoValue - 500;
				break;
			default:
				break;
			}
			if (gain > best_gain) {
				best_gain = gain;
				best.slot = i;
				best.target = 3 + j;
			}
		}
	}
	return best;
}

int stall_breaker(const GameView &v, const CardTable &cards, const TurnMemory &mem)
{
	// b101 (wave 10) lost opponent 17 this way: three 100-BP characters held the
	// field for 11 own turns while the hand filled up with 600-1500 BP characters
	// and the opponent did not attack. Sending the weakest into a counter frees its
	// slot for the next turn; only after two such turns, so a damaged character
	// still blocks while the duel moves.
	if (mem.stall_turns < 2)
		return -1;
	const Side &me = v.me;
	for (const Slot &s : me.slots)
		if (s.empty())
			return -1;
	int best_hand = 0;
	for (int c : me.hand)
		if (cards[c].kind == CardKind::Character && !mem.failed_cards.count(c))
			best_hand = std::max(best_hand, int(cards[c].bp));
	int weakest = -1;
	for (int i = 0; i < 3; ++i) {
		const Slot &s = me.slots[size_t(i)];
		if (can_attack(s) && (weakest < 0 || s.bp < me.slots[size_t(weakest)].bp))
			weakest = i;
	}
	if (weakest < 0 || me.slots[size_t(weakest)].bp + 300 > best_hand)
		return -1;
	return weakest;
}

OwnAction next_own_action(const GameView &v, const CardTable &cards, const TurnMemory &mem)
{
	OwnAction a;
	const Side &me = v.me;

	// 1. Play the most valuable character if a slot is free.
	if (!placed_this_turn(me)) {
		int free_slot = -1;
		for (int i = 0; i < 3; ++i)
			if (me.slots[size_t(i)].empty()) {
				free_slot = i;
				break;
			}
		if (free_slot >= 0) {
			int best = -1, best_v = -1;
			for (int c : me.hand) {
				if (cards[c].kind != CardKind::Character || mem.failed_cards.count(c))
					continue;
				if (place_value(cards[c]) > best_v) {
					best_v = place_value(cards[c]);
					best = c;
				}
			}
			if (best >= 0) {
				a.kind = OwnAction::Place;
				a.card = best;
				a.slot = free_slot;
				return a;
			}
		}
	}

	// 2. Support (+300 BP) a ready character with a partner card from the hand.
	if (!mem.support_done) {
		int best_slot = -1, best_card = -1, best_bp = -1;
		for (int i = 0; i < 3; ++i) {
			const Slot &s = me.slots[size_t(i)];
			if (s.empty() || s.state != SLOT_READY)
				continue;
			const CardInfo &f = cards[s.card];
			for (int c : me.hand) {
				if (mem.failed_cards.count(c) || cards[c].kind != CardKind::Character)
					continue;
				if (std::find(std::begin(f.support), std::end(f.support), c) == std::end(f.support))
					continue;
				// Prefer supporting the strongest, so it beats more blockers.
				if (s.bp > best_bp) {
					best_bp = s.bp;
					best_slot = i;
					best_card = c;
				}
			}
		}
		if (best_slot >= 0) {
			a.kind = OwnAction::Support;
			a.card = best_card;
			a.slot = best_slot;
			return a;
		}
	}

	// 3. Action cards that need no target.
	for (int c : me.hand) {
		if (mem.failed_cards.count(c))
			continue;
		if (action_card_useful(c, v, cards)) {
			a.kind = OwnAction::UseAction;
			a.card = c;
			return a;
		}
	}
	// 3b. 300 damage to one character (えんごしゃげき): KO the strongest opponent
	// character it can KO.
	if (std::count(me.hand.begin(), me.hand.end(), AC_ENGOSHAGEKI) && !mem.failed_cards.count(AC_ENGOSHAGEKI) &&
	    me.sp >= cards[AC_ENGOSHAGEKI].sp) {
		int best = -1;
		for (int i = 0; i < 3; ++i) {
			const Slot &s = v.opp.slots[size_t(i)];
			if (!s.empty() && s.bp <= 300 && (best < 0 || s.bp > v.opp.slots[size_t(best)].bp))
				best = i;
		}
		// Otherwise: the one blocker that stops our strongest ready attacker, when
		// 300 damage brings it below that attacker.
		if (best < 0) {
			int top = 0;
			for (const Slot &s : me.slots)
				if (can_attack(s))
					top = std::max(top, s.bp);
			int stoppers = 0, stopper = -1;
			for (int i = 0; i < 3; ++i) {
				const Slot &s = v.opp.slots[size_t(i)];
				if (can_counter(s) && s.bp >= top) {
					++stoppers;
					stopper = i;
				}
			}
			if (top > 0 && stoppers == 1 && v.opp.slots[size_t(stopper)].bp - 300 < top)
				best = stopper;
		}
		if (best >= 0) {
			a.kind = OwnAction::UseAction;
			a.card = AC_ENGOSHAGEKI;
			a.target = 3 + best;
			return a;
		}
	}

	// 3b'. ダブルKO (two targets): our least valuable character for the opponent's
	// strongest, when that trade is clearly ahead.
	if (std::count(me.hand.begin(), me.hand.end(), AC_DOUBLE_KO) && !mem.failed_cards.count(AC_DOUBLE_KO) &&
	    me.sp >= cards[AC_DOUBLE_KO].sp) {
		int mine = -1, theirs = -1;
		for (int i = 0; i < 3; ++i) {
			const Slot &s = me.slots[size_t(i)];
			if (!s.empty() && (mine < 0 || s.bp < me.slots[size_t(mine)].bp))
				mine = i;
			const Slot &o = v.opp.slots[size_t(i)];
			if (!o.empty() && (theirs < 0 || o.bp > v.opp.slots[size_t(theirs)].bp))
				theirs = i;
		}
		if (mine >= 0 && theirs >= 0 && v.opp.slots[size_t(theirs)].bp >= me.slots[size_t(mine)].bp + 500) {
			a.kind = OwnAction::UseAction;
			a.card = AC_DOUBLE_KO;
			a.target = mine;
			a.target2 = 3 + theirs;
			return a;
		}
	}

	// 3c. +300 BP to one character (かくせい): onto the strongest ready character
	// when that lifts it over every ready opponent, so it can attack safely.
	if (std::count(me.hand.begin(), me.hand.end(), AC_KAKUSEI) && !mem.failed_cards.count(AC_KAKUSEI) &&
	    me.sp >= cards[AC_KAKUSEI].sp) {
		int blocker = -1;
		for (const Slot &s : v.opp.slots)
			if (can_counter(s))
				blocker = std::max(blocker, s.bp);
		int best = -1;
		for (int i = 0; i < 3; ++i) {
			const Slot &s = me.slots[size_t(i)];
			if (can_attack(s) && s.bp <= blocker && s.bp + 300 > blocker &&
			    (best < 0 || s.bp > me.slots[size_t(best)].bp))
				best = i;
		}
		if (best >= 0) {
			a.kind = OwnAction::UseAction;
			a.card = AC_KAKUSEI;
			a.target = best;
			return a;
		}
	}

	// 3d. A ■ ability (battle menu のうりょく) the bot understands.
	{
		const AbilityUse u = choose_ability(v, cards, mem);
		if (u.slot >= 0) {
			a.kind = OwnAction::Ability;
			a.card = me.slots[size_t(u.slot)].card;
			a.slot = u.slot;
			a.target = u.target;
			return a;
		}
	}

	// 4. Attack: the best of every way to attack (or not), see choose_attack.
	if (!mem.attack_failed) {
		const AttackChoice c = choose_attack(v);
		if (!c.attackers.empty()) {
			a.kind = OwnAction::Attack;
			a.attackers = c.attackers;
			a.united = c.united;
			return a;
		}
		const int w = stall_breaker(v, cards, mem);
		if (w >= 0) {
			a.kind = OwnAction::Attack;
			a.attackers = { w };
			return a;
		}
	}

	a.kind = OwnAction::EndTurn;
	return a;
}

BattleResult resolve(int attack_bp, bool united, int block_bp)
{
	BattleResult r;
	if (block_bp < 0) {
		r.hp_damage = attack_bp;
		return r;
	}
	// Each side takes the other's BP as damage (story_duel frames 6400-6880:
	// Alfred 200 countering Al & Ivan 100 ended at 100, Al & Ivan KO'd).
	r.attacker_loss = std::min(attack_bp, block_bp);
	r.blocker_loss = std::min(attack_bp, block_bp);
	r.attacker_ko = block_bp >= attack_bp;
	r.blocker_ko = attack_bp >= block_bp;
	// A united attack also damages the player by the excess (help text 3111).
	if (united && attack_bp > block_bp)
		r.hp_damage = attack_bp - block_bp;
	return r;
}

namespace {

// Value of a battle result for the attacking side: damage to the player, plus
// the defender's lost BP and cards, minus the attacker's.
// Worth of one HP point (percent of one BP point): low while HP is high, more as
// the player gets near 0.
int hp_weight(int hp)
{
	return std::clamp(60 + 80 * (2000 - hp) / 2000, 60, 140);
}

int attack_value(const BattleResult &r, int defender_hp)
{
	return r.hp_damage * hp_weight(defender_hp) / 100 + r.blocker_loss + (r.blocker_ko ? kKoValue : 0) -
	       r.attacker_loss - (r.attacker_ko ? kKoValue : 0);
}

struct Group {
	std::vector<int> members;  // slots
	int bp = 0;
	bool united = false;
};

// The defender's best answer: each ready character counters at most one group.
// Returns the attacker's value of the outcome the defender picks (the lowest), and
// in *assign the blocker slot per group (-1 none).
int best_defence(const std::vector<Group> &groups, const std::vector<int> &blockers_bp,
                 const std::vector<int> &blocker_slots, int defender_hp, std::vector<int> *assign, int *hp_damage)
{
	const size_t n = groups.size();
	std::vector<int> cur(n, -1), best_assign(n, -1);
	int best = 1 << 30, best_hp = 0;
	std::vector<bool> used(blockers_bp.size(), false);
	// Depth-first over groups; at most 3 groups and 3 blockers.
	auto rec = [&](auto &&self, size_t g, int value, int hp) -> void {
		if (g == n) {
			// Losing the duel is the worst outcome for the defender.
			const int v = value + (hp >= defender_hp ? 100000 : 0);
			if (v < best) {
				best = v;
				best_assign = cur;
				best_hp = hp;
			}
			return;
		}
		const BattleResult open = resolve(groups[g].bp, groups[g].united, -1);
		cur[g] = -1;
		self(self, g + 1, value + attack_value(open, defender_hp), hp + open.hp_damage);
		for (size_t b = 0; b < blockers_bp.size(); ++b) {
			if (used[b])
				continue;
			used[b] = true;
			const BattleResult r = resolve(groups[g].bp, groups[g].united, blockers_bp[b]);
			cur[g] = blocker_slots[b];
			self(self, g + 1, value + attack_value(r, defender_hp), hp + r.hp_damage);
			used[b] = false;
		}
		cur[g] = -1;
	};
	rec(rec, 0, 0, 0);
	if (assign)
		*assign = best_assign;
	if (hp_damage)
		*hp_damage = best_hp;
	return best;
}

// What the opponent's next turn is worth to it: all its characters attack solo
// (they unfreeze) and we answer as well as we can with the characters left home.
// *hp_damage is the HP we would lose.
int exposure(const std::vector<int> &their_bp, const std::vector<int> &our_bp, int our_hp, int *hp_damage)
{
	std::vector<Group> groups;
	for (int bp : their_bp)
		groups.push_back({ {}, bp, false });
	std::vector<int> slots(our_bp.size(), 0);
	return std::max(0, best_defence(groups, our_bp, slots, our_hp, nullptr, hp_damage));
}

} // namespace

AttackChoice choose_attack(const GameView &v)
{
	const Side &me = v.me, &opp = v.opp;
	std::vector<int> ready;
	for (int i = 0; i < 3; ++i)
		if (can_attack(me.slots[size_t(i)]))
			ready.push_back(i);
	std::vector<int> blockers_bp, blocker_slots;
	for (int i = 0; i < 3; ++i)
		if (can_counter(opp.slots[size_t(i)])) {
			blockers_bp.push_back(opp.slots[size_t(i)].bp);
			blocker_slots.push_back(i);
		}

	AttackChoice best;  // empty = do not attack
	int best_score = 0;
	{
		// Not attacking: only the exposure counts.
		std::vector<int> their, home;
		for (const Slot &s : opp.slots)
			if (!s.empty())
				their.push_back(s.bp);
		for (const Slot &s : me.slots)
			if (can_counter(s))
				home.push_back(s.bp);
		int exp_hp = 0;
		const int exp = exposure(their, home, me.hp, &exp_hp);
		best_score = -(exp * kExposureWeight) / 100 - (exp_hp >= me.hp ? 5000 : 0);
		best.score = best_score;
	}

	const int n = int(ready.size());
	// Options: any subset attacking solo; with SP, one united pair (or all three)
	// plus the rest solo or at home.
	struct Option { std::vector<Group> groups; bool united; };
	std::vector<Option> options;
	for (int mask = 1; mask < (1 << n); ++mask) {
		Option o;
		o.united = false;
		for (int i = 0; i < n; ++i)
			if (mask & (1 << i))
				o.groups.push_back({ { ready[size_t(i)] }, me.slots[size_t(ready[size_t(i)])].bp, false });
		options.push_back(o);
	}
	if (n >= 2 && me.sp >= kUnitedSp2) {
		for (int i = 0; i < n; ++i)
			for (int j = 0; j < n; ++j) {
				if (i == j)
					continue;
				// Leader i, second j (the order the game asks for them).
				Option o;
				o.united = true;
				Group u{ { ready[size_t(i)], ready[size_t(j)] },
				         me.slots[size_t(ready[size_t(i)])].bp + me.slots[size_t(ready[size_t(j)])].bp, true };
				o.groups.push_back(u);
				options.push_back(o);
			}
	}
	// All three united (10 SP; menu 1203 3がったい). The game asks for the leader and the
	// second member (text 1022); the third is the one left. SP piles up unused against
	// strong opponents, and three 600-700 BP characters together beat any blocker.
	if (n == 3 && me.sp >= kUnitedSp3) {
		for (int i = 0; i < 3; ++i)
			for (int j = 0; j < 3; ++j) {
				if (i == j)
					continue;
				const int k = 3 - i - j;
				Option o;
				o.united = true;
				int bp = 0;
				for (int s : { i, j, k })
					bp += me.slots[size_t(ready[size_t(s)])].bp;
				o.groups.push_back({ { ready[size_t(i)], ready[size_t(j)], ready[size_t(k)] }, bp, true });
				options.push_back(o);
			}
	}

	for (const Option &o : options) {
		std::vector<int> assign;
		int hp_damage = 0;
		const int value = best_defence(o.groups, blockers_bp, blocker_slots, opp.hp, &assign, &hp_damage);
		// After the attack: our attackers are frozen; the opponent's characters
		// that survive attack next turn.
		std::vector<bool> attacking(3, false);
		for (const Group &g : o.groups)
			for (int s : g.members)
				attacking[size_t(s)] = true;
		std::vector<int> home;
		for (int i = 0; i < 3; ++i)
			if (!attacking[size_t(i)] && can_counter(me.slots[size_t(i)]))
				home.push_back(me.slots[size_t(i)].bp);
		std::vector<int> their;
		for (int i = 0; i < 3; ++i) {
			const Slot &s = opp.slots[size_t(i)];
			if (s.empty())
				continue;
			int bp = s.bp;
			for (size_t g = 0; g < o.groups.size(); ++g)
				if (assign[g] == i)
					bp -= std::min(bp, o.groups[g].bp);
			if (bp > 0)
				their.push_back(bp);
		}
		int exp_hp = 0;
		const int exp = exposure(their, home, me.hp, &exp_hp);
		int score = value - (exp * kExposureWeight) / 100;
		if (hp_damage >= opp.hp)
			score += 100000;  // wins even against the best defence
		else if (exp_hp >= me.hp)
			score -= 5000;    // would leave us open to a finishing attack
		if (score > best_score) {
			best_score = score;
			best.attackers.clear();
			for (const Group &g : o.groups)
				for (int s : g.members)
					best.attackers.push_back(s);
			best.united = o.united;
			best.score = score;
		}
	}
	return best;
}

ReactionPlan plan_reaction(const GameView &v, const CardTable &cards, const std::set<int> &failed)
{
	ReactionPlan rp;
	const Side &me = v.me;
	auto have = [&](int c) {
		return std::count(me.hand.begin(), me.hand.end(), c) > 0 && !failed.count(c) && me.sp >= cards[c].sp;
	};
	int strongest = -1;  // the strongest solo attacker
	for (int i = 0; i < 3; ++i) {
		const Slot &s = v.opp.slots[size_t(i)];
		if (!s.empty() && s.attacking() && (strongest < 0 || s.bp > v.opp.slots[size_t(strongest)].bp))
			strongest = i;
	}
	if (strongest < 0)
		return rp;
	// KO every attacker of 800 BP or more (Cハンティング): the answer to opponent 12's
	// 1000-1500 BP characters, which none of ours can counter.
	if (have(RE_CHUNTING) && reaction_no_target_useful(RE_CHUNTING, v)) {
		rp.card = RE_CHUNTING;
		return rp;
	}
	// KO the strongest member of a united attack (Gファントム).
	if (have(RE_GPHANTOM)) {
		int best = -1;
		for (int i = 0; i < 3; ++i) {
			const Slot &s = v.opp.slots[size_t(i)];
			if (!s.empty() && s.attacking() && s.state != SLOT_ATTACKING &&
			    (best < 0 || s.bp > v.opp.slots[size_t(best)].bp))
				best = i;
		}
		if (best >= 0 && v.opp.slots[size_t(best)].bp >= 500) {
			rp.card = RE_GPHANTOM;
			rp.target = 3 + best;
			return rp;
		}
	}
	const int abp = v.opp.slots[size_t(strongest)].bp;
	// 300 damage to the attacker (ロボットパンチ) when that KOs it, or when it lets a
	// counter beat an attacker none of ours beats now (SP piled up unused against
	// opponent 12, wave 6).
	if (have(RE_ROBOT_PUNCH)) {
		bool beaten = false, after = false;
		for (const Slot &s : me.slots) {
			if (!can_counter(s))
				continue;
			beaten |= s.bp > abp;
			after |= s.bp > abp - 300;
		}
		if (abp <= 300 || (!beaten && after)) {
			rp.card = RE_ROBOT_PUNCH;
			rp.target = 3 + strongest;
			return rp;
		}
	}
	// +300 BP to a ready character (バカンス) when that lets it beat the attacker
	// it could not beat before.
	if (have(RE_VACANCE)) {
		int best = -1;
		for (int i = 0; i < 3; ++i) {
			const Slot &s = me.slots[size_t(i)];
			if (can_counter(s) && s.bp <= abp && s.bp + 300 > abp && (best < 0 || s.bp > me.slots[size_t(best)].bp))
				best = i;
		}
		bool already = false;
		for (const Slot &s : me.slots)
			already |= can_counter(s) && s.bp > abp;
		if (best >= 0 && !already) {
			rp.card = RE_VACANCE;
			rp.target = best;
			return rp;
		}
	}
	// Unfreeze our characters (しっかりせんか) when two or more are frozen.
	if (have(RE_SHIKKARI) && count_own(me, frozen) >= 2) {
		rp.card = RE_SHIKKARI;
		return rp;
	}
	// 500 HP (せいえん) when low.
	if (have(RE_SEIEN) && (me.hp <= 1000 || (me.sp >= 12 && me.hp <= 2500))) {
		rp.card = RE_SEIEN;
		return rp;
	}
	return rp;
}

std::vector<CounterPlan> plan_counters(const GameView &v, const CardTable &cards)
{
	(void)cards;
	// Attack groups: a solo attacker (state 4) alone; the members of a united attack
	// (states 5-7) together, with their summed BP. One counter per group.
	std::vector<Group> groups;
	Group united;
	united.united = true;
	for (int i = 0; i < 3; ++i) {
		const Slot &s = v.opp.slots[size_t(i)];
		if (s.empty() || !s.attacking())
			continue;
		if (s.state == SLOT_ATTACKING) {
			groups.push_back({ { i }, s.bp, false });
		} else {
			united.members.push_back(i);
			united.bp += s.bp;
		}
	}
	if (!united.members.empty())
		groups.push_back(united);
	std::vector<int> blockers_bp, blocker_slots;
	for (int i = 0; i < 3; ++i)
		if (can_counter(v.me.slots[size_t(i)])) {
			blockers_bp.push_back(v.me.slots[size_t(i)].bp);
			blocker_slots.push_back(i);
		}
	// Our best answer is the one that leaves the attacker the least.
	std::vector<int> assign;
	best_defence(groups, blockers_bp, blocker_slots, v.me.hp, &assign, nullptr);
	std::vector<CounterPlan> plan;
	for (size_t g = 0; g < groups.size(); ++g) {
		CounterPlan p;
		// A united attack is countered by choosing its leader ("一番手", text 1075):
		// the member with the lowest state (5 = first, 6 = second, 7 = third).
		p.attacker = groups[g].members.front();
		for (int s : groups[g].members)
			if (v.opp.slots[size_t(s)].state < v.opp.slots[size_t(p.attacker)].state)
				p.attacker = s;
		p.counter = assign[g];
		plan.push_back(p);
	}
	return plan;
}

} // namespace cf2bot
