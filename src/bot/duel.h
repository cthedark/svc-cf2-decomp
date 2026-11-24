// SPDX-License-Identifier: MIT
// Duel decisions: pure functions of the perceived state (game_view.h) and the
// card records. The rules they assume are the game's own help pages (text ids
// 3100-3127) and what runs showed; docs/notes-duel.md has the evidence.
//
//  - one character per turn enters play (it cannot attack that turn); playing it
//    adds its SP; one support per turn (+300 BP) onto a ready partner;
//  - action cards cost SP; the attack ends the main phase;
//  - attackers freeze; frozen characters cannot counter; a counter is one to one;
//    in a countered single attack each side takes the other's BP as damage and a
//    character at 0 BP is KO'd; an attack not countered damages the player by the
//    attacker's BP.
#pragma once

#include "game_view.h"
#include "rom_data.h"

#include <map>
#include <set>
#include <vector>

namespace cf2bot {

// What the bot wants to do next in its own main phase.
struct OwnAction {
	enum Kind { None, Place, Support, UseAction, Attack, EndTurn, Ability } kind = None;
	int card = 0;               // Place / Support / UseAction / Ability (the user)
	int slot = -1;              // Place / Support / Ability: own slot 0-2
	std::vector<int> attackers; // Attack: own slots, in order
	bool united = false;        // Attack: the attackers attack together (2 or 3)
	int target = -1;            // UseAction with a target: field index (0-2 own, 3-5 opponent's)
	int target2 = -1;           // a second target (ダブルKO: own first, then the opponent's)
};

// Things already tried this turn, so a refused action is not repeated.
struct TurnMemory {
	int turn = -1;
	std::set<int> failed_cards;  // hand cards whose use was refused
	std::map<int, int> tries;    // attempts per card this turn
	bool support_done = false;
	bool attack_failed = false;
	int actions = 0;
	// Own turns in a row (this one included) that began with our field full and
	// both players' HP unchanged since the turn before (set by the policy).
	int stall_turns = 0;
};

// Action cards the bot knows how to use without choosing a target, and when.
bool action_card_useful(int card, const GameView &v, const CardTable &cards);
// Field clearers (セラフィックW, メガクラッシュ, めっさつ, ヒメのわがまま): BP plus KO
// bonus taken from the opponent's field minus that taken from ours; 0 for others.
int field_effect_gain(int card, const GameView &v);
// Reaction cards with no target (Cハンティング): worth playing against this attack.
bool reaction_no_target_useful(int card, const GameView &v);

OwnAction next_own_action(const GameView &v, const CardTable &cards, const TurnMemory &mem);
// A stalled field (mem.stall_turns >= 2, our three slots full, a hand character at
// least 300 BP above our weakest ready one): that weakest slot, to attack alone and
// free its place; -1 otherwise. Used only when choose_attack finds no attack.
int stall_breaker(const GameView &v, const CardTable &cards, const TurnMemory &mem);

// A ■ (activated) ability worth using now: the user's own slot and the target as a
// field index (3-5 = the opponent's slots), or slot -1. Only abilities that hit one
// opponent character are known (Sダイナマイト, もえろ!しんご, らいこうけん).
struct AbilityUse {
	int slot = -1;
	int target = -1;
};
AbilityUse choose_ability(const GameView &v, const CardTable &cards, const TurnMemory &mem);

// One battle: an attack of attack_bp (united: the members' sum) countered by a
// character of block_bp, or not countered (block_bp < 0).
struct BattleResult {
	int hp_damage = 0;      // to the defending player
	int attacker_loss = 0;  // BP the attacker(s) lose
	int blocker_loss = 0;
	bool attacker_ko = false, blocker_ko = false;
};
BattleResult resolve(int attack_bp, bool united, int block_bp);

// The attack that scores best against the opponent's best counters, counting
// what our frozen attackers leave open next turn. Empty attackers = do not attack.
struct AttackChoice {
	std::vector<int> attackers;  // own slots; united: leader first
	bool united = false;
	int score = 0;
};
AttackChoice choose_attack(const GameView &v);

// Being attacked: for each attacking opponent slot (0-2), the own slot that
// counters it, or -1 to take the damage.
struct CounterPlan {
	int attacker = -1;  // opponent slot
	int counter = -1;   // own slot, -1 = do not counter
};
std::vector<CounterPlan> plan_counters(const GameView &v, const CardTable &cards);

// Being attacked: a reaction card worth playing first (REカード in the counter
// menu), with its target as a field index from the defender's side (0-2 own, 3-5
// the attacker's), or card 0 for none.
struct ReactionPlan {
	int card = 0;
	int target = -1;
};
ReactionPlan plan_reaction(const GameView &v, const CardTable &cards, const std::set<int> &failed);

// Characters that can counter: in play and not frozen.
bool can_counter(const Slot &s);
// Characters that can attack now (ready; just played ones cannot).
bool can_attack(const Slot &s);

} // namespace cf2bot
