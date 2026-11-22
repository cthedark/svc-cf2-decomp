// SPDX-License-Identifier: MIT
#include "policy.h"

#include "duel.h"
#include "game_view.h"
#include "menu_nav.h"
#include "rom_data.h"

#include "town.h"

#include <algorithm>
#include <cstdarg>
#include <map>
#include <set>
#include <string>

namespace cf2bot {

namespace {

constexpr uint8_t UP = 0x01, DOWN = 0x02, LEFT = 0x04, RIGHT = 0x08, BTN_A = 0x10, BTN_B = 0x20, BTN_OPTION = 0x40;

// Battle text ids used as screen identities (main text table, ids 1000-1223).
namespace txt {
constexpr int kSupportDone = 1008;
constexpr int kNoSupportPartner = 1029, kNoAbility = 1030, kAlreadyCountering = 1031;
constexpr int kNewCannotSupport = 1034, kNewCannotAbility = 1035, kNewCannotAttack = 1036;
constexpr int kWhichToCounter = 1039, kChooseSupported = 1040, kSupportOncePerTurn = 1042;
constexpr int kChooseCounter = 1043, kConfirmCounter = 1044, kChooseAttacker = 1046;
constexpr int kNobodyCanAttack = 1047, kConfirmAttack = 1048;
constexpr int kFrozenCannotSupport = 1049, kFrozenCannotAttack = 1052;
constexpr int kNotEnoughSp = 1023, kChooseCard = 1026, kChooseCardSort = 1027;
constexpr int kChooseSecond = 1022, kChoosePlace = 1060, kCannotChoose = 1076;
constexpr int kNotAttacking = 1033;
constexpr int kNoReThisTurn = 1326, kReBlocked = 1332;
constexpr int kLastBattleText = 1399;  // battle texts run 1000-1335
constexpr int kCannotCounterWith = 1102, kCannotBeCountered = 1103, kCannotAttackWith = 1106;
constexpr int kBattleMenu = 1200, kCounterMenu = 1201, kSoloUnited2 = 1202, kSoloUnited3 = 1203;
constexpr int kUseData = 1204, kInspectMenu = 1205;
} // namespace txt

bool is_error_text(int id)
{
	switch (id) {
	case txt::kNotEnoughSp:
	case txt::kNoSupportPartner:
	case txt::kNoAbility:
	case txt::kAlreadyCountering:
	case 1032:
	case txt::kNotAttacking:
	case txt::kNewCannotSupport:
	case txt::kNewCannotAbility:
	case txt::kNewCannotAttack:
	case 1037:
	case txt::kSupportOncePerTurn:
	case txt::kNobodyCanAttack:
	case txt::kFrozenCannotSupport:
	case 1050:
	case 1051:
	case txt::kFrozenCannotAttack:
	case 1058:
	case 1059:
	case 1061:
	case txt::kCannotChoose:
	case txt::kCannotCounterWith:
	case txt::kCannotBeCountered:
	case txt::kCannotAttackWith:
	case txt::kNoReThisTurn:
	case txt::kReBlocked:
		return true;
	default:
		return false;
	}
}

enum class Ctx {
	None, BattleMenu, HandList, UseData, PlaceSlot, AttackSelect, AttackKind, YesNo, CounterMenu,
	CounterSelect, CounterTarget, OtherMenu, TargetSelect, Error, Message,
};

const char *ctx_name(Ctx c)
{
	switch (c) {
	case Ctx::None: return "none";
	case Ctx::BattleMenu: return "battle-menu";
	case Ctx::HandList: return "hand-list";
	case Ctx::UseData: return "use-data";
	case Ctx::PlaceSlot: return "place-slot";
	case Ctx::AttackSelect: return "attack-select";
	case Ctx::AttackKind: return "attack-kind";
	case Ctx::YesNo: return "yes-no";
	case Ctx::CounterMenu: return "counter-menu";
	case Ctx::CounterSelect: return "counter-select";
	case Ctx::CounterTarget: return "counter-target";
	case Ctx::OtherMenu: return "other-menu";
	case Ctx::TargetSelect: return "target-select";
	case Ctx::Error: return "error";
	case Ctx::Message: return "message";
	}
	return "?";
}

class PolicyBot final : public Bot {
public:
	PolicyBot(const PolicyOptions &o, std::FILE *log) : m_opt(o), m_log(log) {}

	uint8_t next(const Memory &mem, uint64_t frame, uint8_t scripted) override;
	bool done() const override { return m_done; }
	std::string report() const override;

private:
	PolicyOptions m_opt;
	std::FILE *m_log;
	TextIndex m_text;
	CardTable m_cards;
	bool m_done = false;
	uint64_t m_frame = 0;
	std::FILE *m_dump = nullptr;

	// Pacing: a press is held for m_hold frames, then nothing for m_gap frames,
	// then the bot waits until the screen has been unchanged for kSettle frames.
	uint8_t m_pad = 0;
	int m_hold = 0, m_gap = 0;
	uint64_t m_sig = 0;
	int m_stable = 0;
	static constexpr int kSettle = 3;
	static constexpr int kMessageWait = 12;  // frames a battle message stands before A

	// Duel bookkeeping.
	bool m_in_duel = false;
	int m_out_of_duel = 0;
	int m_last_me_hp = 0, m_last_opp_hp = 0, m_duel_turns = 0;
	bool m_scripted = true;   // duel mode: the script drives until the first duel
	TurnMemory m_turn;
	OwnAction m_action;
	int m_action_turn = -1, m_action_copies = 0;
	int m_last_prompt = -1;   // last non-menu text id seen (context of a yes/no)
	std::vector<CounterPlan> m_counter;
	int m_counter_key = -1;
	std::set<int> m_refused_targets;  // 0x4B9C values the game refused this attack
	int m_re_card = 0, m_re_copies = 0;  // reaction card being played
	std::set<int> m_re_failed;
	int m_target_tries = 0;
	int m_moves_same = 0;     // presses without the cursor moving
	int m_move_ctx = -1, m_move_count = 0;  // presses in the current screen
	int m_option_tries = 0;
	int m_hand_backs = 0;
	int m_last_cursor = -1;
	int m_duels_won = 0, m_duels_lost = 0;
	std::vector<std::string> m_events;

	void logf(const char *fmt, ...);
	void press(uint8_t pad, int hold = 3, int gap = 5)
	{
		m_pad = pad;
		m_hold = hold;
		m_gap = gap;
		if (pad == BTN_A) {
			// The same A on the same unchanged screen twice: the screen is not what
			// it looks like (a card data page keeps the list's text), so back out.
			const bool same = m_cur_ptr == m_last_a_ptr && m_cur_ctx == m_last_a_ctx && m_cur_cursor == m_last_a_cursor;
			m_same_a = same ? m_same_a + 1 : 0;
			m_last_a_ptr = m_cur_ptr;
			m_last_a_ctx = m_cur_ctx;
			m_last_a_cursor = m_cur_cursor;
			if (m_same_a >= 2 && m_cur_ctx != int(Ctx::Message) && m_cur_ctx < 100) {
				m_same_a = 0;
				// A card whose A opens only its data page cannot be used now.
				if (m_cur_ctx == int(Ctx::HandList) && m_action.card > 0)
					m_turn.failed_cards.insert(m_action.card);
				m_pad = BTN_B;
				logf("same A twice on %s: B instead", ctx_name(Ctx(m_cur_ctx)));
				return;
			}
			m_a_ptr = m_cur_ptr;
			m_a_ctx = m_cur_ctx;
			m_a_cursor = m_cur_cursor;
			m_a_frame = m_frame;
		}
	}
	// The last A: a confirmation is not repeated while its screen is still up
	// (yes/no prompts stay "current" through the battle animation they start).
	uint32_t m_cur_ptr = 0, m_a_ptr = 0;
	int m_cur_ctx = -1, m_a_ctx = -2, m_cur_cursor = -1, m_a_cursor = -2;
	uint32_t m_last_a_ptr = 0;
	int m_last_a_ctx = -1, m_last_a_cursor = -1, m_same_a = 0;
	uint64_t m_a_frame = 0;
	Ctx classify(const GameView &v) const;
	bool decide_duel(const Memory &mem, const GameView &v, Ctx c);
	bool decide_story(const Memory &mem, const GameView &v);
	bool decide_town(const Memory &mem, const GameView &v);
	bool decide_shop(const GameView &v);
	int m_shop_exchanges = 0, m_shop_rights = 0, m_shop_last_item = -1;
	int m_trades = 0, m_milestone_text = -1;
	uint64_t m_shop_seen_frame = 0, m_trade_seen_frame = 0;
	void note_milestones(const GameView &v);
	std::set<int> m_shop_tried;

	// Story / town state.
	TownWalker m_walker;
	std::map<int, int> m_visits;          // place -> entries since the story flags last changed
	std::vector<int> m_priority;          // places in the order they opened (newest first)
	std::set<int> m_open;
	uint64_t m_flags_hash = 0;
	int m_target = -1;
	std::map<int, std::set<int>> m_menu_chosen;  // menu text id -> items chosen during this place visit
	int m_name_entry_presses = 0;
	void move_or_press(int cur, int target, uint8_t step, const char *what, int max_moves = 30);
};

void PolicyBot::logf(const char *fmt, ...)
{
	if (!m_log || m_opt.verbose <= 0)
		return;
	std::fprintf(m_log, "%llu ", static_cast<unsigned long long>(m_frame));
	va_list ap;
	va_start(ap, fmt);
	std::vfprintf(m_log, fmt, ap);
	va_end(ap);
	std::fputc('\n', m_log);
}

Ctx PolicyBot::classify(const GameView &v) const
{
	const bool menu_current = v.menu_up && v.text_id == v.menu_id;
	if (menu_current) {
		switch (v.menu_id) {
		case txt::kBattleMenu: return v.side == 0 ? Ctx::BattleMenu : Ctx::None;
		case txt::kCounterMenu: return Ctx::CounterMenu;
		case txt::kSoloUnited2:
		case txt::kSoloUnited3: return Ctx::AttackKind;
		case txt::kUseData: return Ctx::UseData;
		case 1206: case 1207: case 1210: case 1211: case 1213: case 1214: case 1215: case 1216:
			return Ctx::YesNo;
		default:
			if (v.menu_id >= 1205 && v.menu_id <= 1223)
				return Ctx::OtherMenu;
			break;
		}
	}
	switch (v.text_id) {
	case txt::kChooseCard:
	case txt::kChooseCardSort: return Ctx::HandList;
	case txt::kChoosePlace:
	case txt::kChooseSupported: return Ctx::PlaceSlot;
	case txt::kChooseAttacker:
	case txt::kChooseSecond: return Ctx::AttackSelect;
	case txt::kChooseCounter: return Ctx::CounterSelect;
	case txt::kWhichToCounter: return Ctx::CounterTarget;
	case 1056: case 1057: case 1065: case 1075: case 1077: case 1078: case 1081: case 1331:
		return Ctx::TargetSelect;
	default: break;
	}
	if (is_error_text(v.text_id))
		return Ctx::Error;
	return Ctx::Message;
}

void PolicyBot::move_or_press(int cur, int target, uint8_t step, const char *what, int max_moves)
{
	if (cur == m_last_cursor)
		++m_moves_same;
	else
		m_moves_same = 0;
	m_last_cursor = cur;
	++m_move_count;
	if (cur == target || step == 0 || m_moves_same > 6 || m_move_count > max_moves) {
		m_move_count = 0;
		logf("%s: A at %d (want %d)", what, cur, target);
		m_moves_same = 0;
		m_last_cursor = -1;
		press(BTN_A);
		return;
	}
	if (m_opt.verbose >= 2)
		logf("%s: move %02X at %d (want %d)", what, step, cur, target);
	press(step);
}

bool PolicyBot::decide_duel(const Memory &mem, const GameView &v, Ctx c)
{
	if (v.side == 0 && v.turn != m_turn.turn) {
		m_re_failed.clear();
		m_re_card = 0;
		m_turn = TurnMemory{};
		m_turn.turn = v.turn;
		m_action = OwnAction{};
		logf("turn %d: me hp %d sp %d, opp hp %d sp %d | %s", v.turn, v.me.hp, v.me.sp, v.opp.hp, v.opp.sp,
		     v.summary(m_cards).c_str());
	}
	const auto items = [&]() { return read_menu_items(mem, mem.u32(ram::kMenuRecord)); };
	if (int(c) != m_move_ctx) {
		m_move_ctx = int(c);
		m_move_count = 0;
		m_moves_same = 0;
		m_last_cursor = -1;
	}

	switch (c) {
	case Ctx::BattleMenu: {
		// Back at the menu: did the last card action happen? (the card left the hand)
		if (m_action.card > 0 && m_action_turn == v.turn) {
			const int now = int(std::count(v.me.hand.begin(), v.me.hand.end(), m_action.card));
			if (now >= m_action_copies) {
				if (++m_turn.tries[m_action.card] >= 2)
					m_turn.failed_cards.insert(m_action.card);
			} else if (m_action.kind == OwnAction::Support) {
				m_turn.support_done = true;
			}
		}
		m_action = next_own_action(v, m_cards, m_turn);
		m_action_turn = v.turn;
		m_action_copies = int(std::count(v.me.hand.begin(), v.me.hand.end(), m_action.card));
		int want = 5;
		switch (m_action.kind) {
		case OwnAction::Place:
		case OwnAction::Support:
		case OwnAction::UseAction: want = 0; break;
		case OwnAction::Attack: want = 3; break;
		default: want = 5; break;
		}
		if (v.menu_cursor == want)
			logf("menu: %s card %d slot %d (attackers %zu)",
			     m_action.kind == OwnAction::Place ? "place" : m_action.kind == OwnAction::Support ? "support"
			     : m_action.kind == OwnAction::UseAction ? "use" : m_action.kind == OwnAction::Attack ? "attack" : "end",
			     m_action.card, m_action.slot, m_action.attackers.size());
		move_or_press(v.menu_cursor, want, menu_step(items(), v.menu_cursor, want), "battle-menu");
		return true;
	}
	case Ctx::HandList: {
		const bool wants_card = m_action.kind == OwnAction::Place || m_action.kind == OwnAction::Support ||
		                        m_action.kind == OwnAction::UseAction;
		int idx = -1;
		if (wants_card && v.list_ptr >= 0x4000) {
			for (int i = 0; i < v.list_count; ++i)
				if (mem.u16(v.list_ptr + 2 * uint32_t(i)) == m_action.card) {
					idx = i;
					break;
				}
		}
		if (idx < 0) {
			// Not ours to choose (an effect asks for a card): B backs out; when B
			// does nothing, take the cursor's card.
			const bool give_in = ++m_hand_backs > 3;
			logf("hand-list: card %d not listed, %s", m_action.card, give_in ? "A" : "back");
			if (give_in)
				m_hand_backs = 0;
			press(give_in ? BTN_A : BTN_B);
			return true;
		}
		m_hand_backs = 0;
		move_or_press(v.list_index, idx, v.list_index < idx ? DOWN : UP, "hand-list");
		return true;
	}
	case Ctx::UseData:
		if (m_action.kind == OwnAction::None || m_action.kind == OwnAction::Attack || m_action.kind == OwnAction::EndTurn) {
			press(BTN_B);
			return true;
		}
		move_or_press(v.menu_cursor, 0, menu_step(items(), v.menu_cursor, 0), "use-data");
		return true;
	case Ctx::PlaceSlot: {
		int want = m_action.slot;
		if (want < 0) {
			press(BTN_B);
			return true;
		}
		if (v.field_cursor == want && m_action.kind == OwnAction::Support)
			m_turn.support_done = true;
		move_or_press(v.field_cursor, want, ring_step(v.field_cursor, want, 3, RIGHT, LEFT), "place-slot");
		return true;
	}
	case Ctx::AttackSelect: {
		int want = -1;
		if (m_action.kind == OwnAction::Attack)
			for (int s : m_action.attackers)
				if (v.me.slots[size_t(s)].state == SLOT_READY) {
					want = s;
					break;
				}
		if (want < 0) {
			// All chosen: OPTION ends the choice (0x216ADF: OPTION with an attacker
			// chosen goes on to the attack); with none chosen, or when OPTION does
			// nothing, back out.
			bool chosen = false;
			for (const Slot &s : v.me.slots)
				chosen |= s.attacking();
			const bool option = chosen && m_option_tries < 3;
			m_option_tries = option ? m_option_tries + 1 : 0;
			logf("attack-select: done, %s", option ? "OPTION" : "back");
			press(option ? BTN_OPTION : BTN_B);
			return true;
		}
		m_option_tries = 0;
		// The second member of a united attack is chosen with 0x4B9C, the first
		// (and solo attackers) with 0x4B9A.
		const int cur = v.text_id == txt::kChooseSecond ? v.duel_raw[2] : v.field_cursor;
		move_or_press(cur, want, ring_step(cur, want, 3, RIGHT, LEFT), "attack-select");
		return true;
	}
	case Ctx::AttackKind: {
		// たんどく (0) / 2がったい (1) / 3がったい (2)
		int want = 0;
		if (m_action.kind == OwnAction::Attack && m_action.united)
			want = int(m_action.attackers.size()) - 1;
		if (want >= int(items().size()))
			want = 0;
		move_or_press(v.menu_cursor, want, menu_step(items(), v.menu_cursor, want), "attack-kind");
		return true;
	}
	case Ctx::YesNo: {
		int want = 0;  // はい
		if (m_last_prompt == txt::kConfirmAttack && m_action.kind == OwnAction::Attack) {
			for (int s : m_action.attackers)
				if (v.me.slots[size_t(s)].state == SLOT_READY)
					want = 1;  // more attackers to add first
		}
		if (m_last_prompt == txt::kConfirmCounter) {
			for (const CounterPlan &p : m_counter)
				if (p.counter >= 0 && v.me.slots[size_t(p.counter)].state != SLOT_COUNTER)
					want = 1;
		}
		move_or_press(v.menu_cursor, want, menu_step(items(), v.menu_cursor, want), "yes-no");
		return true;
	}
	case Ctx::CounterMenu: {
		// A new attack: plan the counters once.
		int key = v.turn * 64;
		for (int i = 0; i < 3; ++i)
			if (v.opp.slots[size_t(i)].attacking())
				key += 1 << i;
		if (key != m_counter_key) {
			m_counter = plan_counters(v, m_cards);
			m_counter_key = key;
			m_refused_targets.clear();
			m_target_tries = 0;
			for (const CounterPlan &p : m_counter)
				logf("attacked by opp slot %d (%d, bp %d): counter with %d", p.attacker,
				     v.opp.slots[size_t(p.attacker)].card, v.opp.slots[size_t(p.attacker)].bp, p.counter);
		}
		// A reaction card first (REカード, item 1); the counters are planned again
		// on the changed field when the menu comes back.
		if (m_re_card > 0) {
			const int now = int(std::count(v.me.hand.begin(), v.me.hand.end(), m_re_card));
			if (now >= m_re_copies)
				m_re_failed.insert(m_re_card);
			else
				m_counter_key = -1;
			m_re_card = 0;
			if (m_counter_key < 0) {
				m_counter = plan_counters(v, m_cards);
				m_counter_key = key;
			}
		}
		bool any_counter_set = false;
		for (const Slot &s : v.me.slots)
			any_counter_set |= !s.empty() && s.state == SLOT_COUNTER;
		const ReactionPlan rp = any_counter_set ? ReactionPlan{} : plan_reaction(v, m_cards, m_re_failed);
		if (rp.card > 0) {
			if (v.menu_cursor == 1) {
				logf("reaction card %d (target %d)", rp.card, rp.target);
				m_action = OwnAction{};
				m_action.kind = OwnAction::UseAction;
				m_action.card = rp.card;
				m_action.target = rp.target;
				m_re_card = rp.card;
				m_re_copies = int(std::count(v.me.hand.begin(), v.me.hand.end(), rp.card));
			}
			move_or_press(v.menu_cursor, 1, menu_step(items(), v.menu_cursor, 1), "counter-menu (RE)");
			return true;
		}
		bool pending = false;
		for (const CounterPlan &p : m_counter)
			if (p.counter >= 0 && v.me.slots[size_t(p.counter)].state != SLOT_COUNTER)
				pending = true;
		const int want = pending ? 0 : 2;
		move_or_press(v.menu_cursor, want, menu_step(items(), v.menu_cursor, want), "counter-menu");
		return true;
	}
	case Ctx::CounterSelect: {
		int want = -1;
		for (const CounterPlan &p : m_counter)
			if (p.counter >= 0 && v.me.slots[size_t(p.counter)].state != SLOT_COUNTER) {
				want = p.counter;
				break;
			}
		if (want < 0) {
			press(BTN_B);
			return true;
		}
		move_or_press(v.field_cursor, want, ring_step(v.field_cursor, want, 3, RIGHT, LEFT), "counter-select");
		return true;
	}
	case Ctx::CounterTarget: {
		// The attacker the chosen counter was planned against (0x4B9C, 3-5).
		int want = -1;
		for (const CounterPlan &p : m_counter)
			if (p.counter >= 0 && v.me.slots[size_t(p.counter)].state != SLOT_COUNTER) {
				want = 3 + p.attacker;
				break;
			}
		const int cur = v.duel_raw[2];
		if (want < 0)
			want = cur;
		if (m_opt.verbose >= 2)
			logf("counter-target view: %s", v.summary(m_cards).c_str());
		// The cursor visits only the attackers this counter may take (seen: it can
		// skip one); when the planned one is not among them, take any position the
		// game has not refused.
		if (m_refused_targets.count(cur)) {
			press(++m_move_count < 8 ? RIGHT : BTN_B);  // B: no attacker left for this counter
			return true;
		}
		// A counter that keeps coming back here (an unknown follow-up refused it):
		// give up countering this attack.
		if (++m_target_tries > 12) {
			logf("counter-target: giving up the counters of this attack");
			for (CounterPlan &p : m_counter)
				if (p.counter >= 0 && v.me.slots[size_t(p.counter)].state != SLOT_COUNTER)
					p.counter = -1;
			press(BTN_B);
			return true;
		}
		// The opponent's row is drawn mirrored: RIGHT lowers 0x4B9C (3 -> 5 -> 4 -> 3).
		move_or_press(cur, want, ring_step(cur - 3, want - 3, 3, LEFT, RIGHT), "counter-target", 4);
		return true;
	}
	case Ctx::OtherMenu:
		if (v.menu_id == txt::kInspectMenu) {
			press(BTN_B);
			return true;
		}
		logf("menu %d: default", v.menu_id);
		press(BTN_A);
		return true;
	case Ctx::TargetSelect: {
		if (v.side == 1 && !(m_re_card > 0 && m_action.target >= 0)) {
			// 1075 "一番手のキャラを選んでください" after choosing to counter a united
			// attack: take the cursor's default.
			logf("target %d while defending: A at %d/%d | %s", v.text_id, v.field_cursor, v.duel_raw[2],
			     v.summary(m_cards).c_str());
			press(BTN_A);
			return true;
		}
		if (m_opt.verbose >= 2)
			logf("target view: %s", v.summary(m_cards).c_str());
		int want = m_action.target;
		const int cur = v.target_cursor >= 0 ? v.target_cursor : v.field_cursor;
		// Card targets are counted from the side playing the card (0x4B80): a
		// reaction card played while defending names our slots 3-5.
		if (want >= 0 && v.side == 1)
			want = (want + 3) % 6;
		if (want >= 0 && !(v.target_mask & (1 << want)) && v.target_mask) {
			logf("target %d: %d not allowed (mask %02X)", v.text_id, want, v.target_mask);
			want = -1;
		}
		if (want < 0 || cur > 5) {
			logf("target %d: default (cursor %d)", v.text_id, cur);
			press(BTN_A);
			return true;
		}
		// Own row: RIGHT raises the cursor; the opponent's row is mirrored.
		const uint8_t step = (cur / 3 != want / 3) ? (want >= 3 ? UP : DOWN)
		                     : want >= 3          ? ring_step(cur % 3, want % 3, 3, LEFT, RIGHT)
		                                          : ring_step(cur % 3, want % 3, 3, RIGHT, LEFT);
		move_or_press(cur, want, step, "target", 8);
		return true;
	}
	case Ctx::Error:
		if (m_re_card > 0) {
			// A reaction card refused (1326, 1332: an ability or card stops RE cards).
			logf("reaction card %d refused: text %d", m_re_card, v.text_id);
			m_re_failed.insert(m_re_card);
			m_re_card = 0;
			m_action = OwnAction{};
			press(BTN_A);
			return true;
		}
		if (v.side == 1) {
			// A refused counter: 1103 = this attacker cannot be countered (its ●
			// ability), so no counter goes to it; otherwise drop the pending pair.
			const int at = v.duel_raw[2] - 3;
			bool dropped = false;
			for (CounterPlan &p : m_counter) {
				const bool pending = p.counter >= 0 && v.me.slots[size_t(p.counter)].state != SLOT_COUNTER;
				if (pending && ((v.text_id == txt::kCannotBeCountered && p.attacker == at) ||
				                (v.text_id != txt::kCannotBeCountered && !dropped))) {
					p.counter = -1;
					dropped = true;
				}
			}
			if (v.text_id == txt::kCannotBeCountered || v.text_id == txt::kNotAttacking ||
			    v.text_id == txt::kAlreadyCountering)
				m_refused_targets.insert(v.duel_raw[2]);
			logf("counter refused: text %d (attacker %d)", v.text_id, at);
			press(BTN_A);  // the message pages back to the choice
			return true;
		}
		logf("refused: text %d (action %d card %d)", v.text_id, int(m_action.kind), m_action.card);
		if (m_action.kind == OwnAction::Attack)
			m_turn.attack_failed = true;
		else if (m_action.card > 0)
			m_turn.failed_cards.insert(m_action.card);
		if (v.text_id == txt::kSupportOncePerTurn)
			m_turn.support_done = true;
		m_action = OwnAction{};
		press(BTN_B);
		return true;
	default:
		return false;
	}
}

// System and story texts that identify screens outside duels (main text table).
namespace stxt {
constexpr int kEnterName = 15;
constexpr int kCardGet = 64, kCardsReceived = 360;
constexpr int kSchoolRooms = 6201;
constexpr int kKidoShopChoice = 5401, kTradeShopChoice = 5501;
constexpr int kShopWantList = 560;  // "ほしいカードを選んでくれ!"
constexpr int kGotCharCard = 569, kGotReactionCard = 571;  // "…を入手しました"
constexpr int kTradePickRarity = 572;  // "トレードマシンに入れるカードのレアリティを…"
constexpr int kTradeCardOut = 576;     // "カードが出てきました"
} // namespace stxt
constexpr uint32_t kTutorialStepMenuPc = 0x247497;  // tutorial step menu (B leaves the tutorial)
constexpr uint32_t kStoryWaitsForMapPc = 0x208020;  // story task while the town map runs

bool PolicyBot::decide_town(const Memory &mem, const GameView &v)
{
	if (v.px % 8 != 0 || v.py % 8 != 0 || m_stable < 4)
		return false;  // still walking
	const std::vector<Place> places = read_places(mem);
	if (places.empty())
		return false;
	// Story progress (any story flag changed) makes every place worth a visit again.
	uint64_t h = 1469598103934665603ULL;
	for (uint32_t a = 0; a < 0x80; ++a)  // 0x5AE4 on are other variables
		h = (h ^ mem.u8(ram::kStoryFlags + a)) * 1099511628211ULL;
	if (h != m_flags_hash) {
		if (m_flags_hash != 0)
			logf("town: story flags changed, visits reset");
		m_flags_hash = h;
		m_visits.clear();
	}
	for (const Place &p : places) {
		if (p.open && !m_open.count(p.id)) {
			m_open.insert(p.id);
			m_priority.insert(m_priority.begin(), p.id);
			logf("town: place %d open (%d-%d, %d-%d)", p.id, p.x0, p.x1, p.y0, p.y1);
		}
	}
	// Target: the most recently opened place visited least.
	const Place *target = nullptr;
	int best_visits = 1 << 30;
	for (int id : m_priority) {
		for (const Place &p : places) {
			if (p.id == id && p.open && m_visits[id] < best_visits) {
				best_visits = m_visits[id];
				target = &p;
			}
		}
	}
	if (!target)
		return false;
	if (target->id != m_target) {
		m_target = target->id;
		logf("town: going to place %d (visits %d) from %d,%d", target->id, best_visits, v.px, v.py);
	}
	if (v.place_here == target->id || target->contains(v.px, v.py)) {
		++m_visits[target->id];
		m_walker.forget_move();
		m_menu_chosen.clear();
		logf("town: enter place %d", target->id);
		press(BTN_A);
		return true;
	}
	const int d = m_walker.next(v.px, v.py, *target);
	if (d < 0) {
		logf("town: place %d unreachable from %d,%d (%zu nodes)", target->id, v.px, v.py, m_walker.nodes());
		m_visits[target->id] += 100;
		return false;
	}
	press(TownWalker::kDirPad[d], 3, 2);
	return true;
}

// Milestones for the report, seen whoever presses the buttons (also when only
// replaying a recording): a card got in the shop, a card out of the trade machine.
void PolicyBot::note_milestones(const GameView &v)
{
	auto note = [&](const char *what) {
		char b[96];
		std::snprintf(b, sizeof b, "frame %llu: %s (text %d)", static_cast<unsigned long long>(m_frame), what, v.text_id);
		m_events.push_back(b);
		logf("%s", b);
	};
	// The "got a card" texts also follow other card gifts, so they count only
	// shortly after the shop's give list or the trade machine's prompts were up.
	if (v.shop_task)
		m_shop_seen_frame = m_frame;
	if (v.text_id >= stxt::kTradePickRarity && v.text_id < stxt::kTradeCardOut)
		m_trade_seen_frame = m_frame;
	const bool got = v.text_id >= stxt::kGotCharCard && v.text_id <= stxt::kGotReactionCard &&
	                 m_shop_seen_frame && m_frame - m_shop_seen_frame < 1200;
	const bool traded = v.text_id == stxt::kTradeCardOut && m_trade_seen_frame && m_frame - m_trade_seen_frame < 1200;
	if ((got || traded) && v.text_id != m_milestone_text) {
		if (got) {
			++m_shop_exchanges;
			note("card shop exchange done");
		} else {
			++m_trades;
			note("trade machine gave a card");
		}
	}
	m_milestone_text = (got || traded) ? v.text_id : -1;
}

// The shop's give list: choose three cards (A opens one card's count, RIGHT adds
// one, A closes it; with three chosen, A goes on to the confirmation).
bool PolicyBot::decide_shop(const GameView &v)
{
	if (m_stable < 6)
		return false;
	if (m_shop_exchanges > 0) {
		press(BTN_B);
		return true;
	}
	if (v.shop_mode == 2) {
		if (v.shop_chosen < 3 && m_shop_rights < 3) {
			++m_shop_rights;
			press(RIGHT);
		} else {
			logf("shop: card %d done, %d chosen", v.shop_card, v.shop_chosen);
			press(BTN_A);
		}
		return true;
	}
	if (v.shop_chosen >= 3) {
		press(BTN_A);
		return true;
	}
	if (!m_shop_tried.count(v.shop_item)) {
		m_shop_tried.insert(v.shop_item);
		m_shop_rights = 0;
		logf("shop: try item %d (card %d), %d chosen", v.shop_item, v.shop_card, v.shop_chosen);
		press(BTN_A);
		return true;
	}
	if (m_shop_tried.size() > 30 || v.shop_item == m_shop_last_item) {
		logf("shop: not enough cards to give; leaving");
		m_shop_exchanges = -1000;  // give up for this run
		press(BTN_B);
		return true;
	}
	m_shop_last_item = v.shop_item;
	press(DOWN);
	return true;
}

bool PolicyBot::decide_story(const Memory &mem, const GameView &v)
{
	// The map task stays in the chain under the place menus; the map itself has
	// the input while the story task waits at 0x208020.
	if (v.town_map && v.scene_pc == kStoryWaitsForMapPc)
		return decide_town(mem, v);
	if (v.scene_pc == kTutorialStepMenuPc) {
		logf("tutorial step menu: B");
		press(BTN_B);
		return true;
	}
	// Card shop.
	if (v.shop_task)
		return decide_shop(v);
	m_shop_tried.clear();
	if (v.text_id == stxt::kShopWantList && m_shop_exchanges > 0 && m_stable >= 20) {
		press(BTN_B);  // one exchange is enough: leave the shop
		return true;
	}
	const bool menu_current = v.menu_up && v.text_id == v.menu_id && v.text_id >= 0;
	if (menu_current) {
		const auto items = read_menu_items(mem, mem.u32(ram::kMenuRecord));
		const int n = int(items.size());
		int want = v.menu_cursor;
		auto &chosen = m_menu_chosen[v.menu_id];
		if (v.menu_id == stxt::kSchoolRooms || v.menu_id == 6202 || v.menu_id == 6203) {
			// Rooms: each once per visit, then the last item (leave).
			want = n - 1;
			for (int i = 0; i < n - 1; ++i)
				if (!chosen.count(i)) {
					want = i;
					break;
				}
		} else if (v.menu_id >= 5000 && v.menu_id < 6200) {
			// Texts 5000-6199 are the revisit talks at places: optional duels
			// ("また来たでゴザルか?"). Decline them ("やだ!", "しない!", "用はない") unless
			// asked to play them.
			want = m_opt.free_duels ? 0 : n - 1;
		} else if (v.menu_id == 800) {
			press(BTN_B);  // town map OPTION MENU
			return true;
		} else if (n == 2) {
			want = 0;      // おう! / する! / はい ...
		}
		if (want < 0 || want >= n)
			want = 0;
		if (v.menu_cursor == want) {
			chosen.insert(want);
			logf("menu %d: item %d of %d", v.menu_id, want, n);
		}
		move_or_press(v.menu_cursor, want, menu_step(items, v.menu_cursor, want), "story-menu");
		return true;
	}
	if (v.text_id == stxt::kCardGet || v.text_id == stxt::kCardsReceived) {
		if (m_stable >= 10) {
			press(BTN_B);
			return true;
		}
		return false;
	}
	if (v.text_id == stxt::kEnterName && m_stable >= 20) {
		// Keep the default name: OPTION goes to the end of the entry.
		logf("name entry: OPTION");
		press(++m_name_entry_presses % 3 ? BTN_OPTION : BTN_A);
		return true;
	}
	// Choices inside dialogue (code 09/0A): the place menus that lead to the shop
	// and the trade machine.
	if (v.menu_up && (v.text_id == stxt::kKidoShopChoice || v.text_id == stxt::kTradeShopChoice)) {
		// ショップ / トレードマシン once; after that, B leaves the place.
		const bool done = v.text_id == stxt::kKidoShopChoice ? m_shop_exchanges != 0 : m_trades != 0;
		if (done) {
			if (m_stable >= 10)
				press(BTN_B);
			return m_stable >= 10;
		}
		const int want = 1;
		move_or_press(v.menu_cursor, want, ring_step(v.menu_cursor, want, std::max(2, v.menu_count), DOWN, UP),
		              "shop-choice", 6);
		return true;
	}
	// Dialogue: A once the page has stood a while. The seed varies the wait, which
	// moves later presses to other frames; the game stirs its random numbers with
	// the frame counter (0x200700), so each seed deals other cards.
	if (m_stable >= 30 + int(m_opt.seed % 17)) {
		press(BTN_A);
		return true;
	}
	return false;
}

uint8_t PolicyBot::next(const Memory &mem, uint64_t frame, uint8_t scripted)
{
	m_frame = frame;
	if (!m_text.loaded()) {
		m_text.load(mem);
		m_cards.load(mem);
	}
	if (!m_opt.dump_path.empty() && frame >= m_opt.dump_from && frame <= m_opt.dump_to) {
		if (!m_dump)
			m_dump = std::fopen(m_opt.dump_path.c_str(), "wb");
		if (m_dump) {
			uint8_t buf[0x3000];
			for (uint32_t a = 0; a < sizeof buf; ++a)
				buf[a] = mem.u8(0x4000 + a);
			std::fwrite(buf, 1, sizeof buf, m_dump);
			if (frame == m_opt.dump_to)
				std::fclose(m_dump), m_dump = nullptr;
		}
	}
	if (m_hold > 0) {
		--m_hold;
		return m_pad;
	}
	if (m_gap > 0) {
		--m_gap;
		m_stable = 0;
		return 0;
	}

	const GameView v = read_view(mem, m_text);
	uint64_t sig = v.scene_pc;
	sig = sig * 31 + v.text_ptr;
	sig = sig * 31 + (v.menu_up ? 1 : 0) + 2 * uint64_t(v.menu_cursor);
	sig = sig * 31 + uint64_t(v.list_index) + 256 * uint64_t(v.list_row);
	sig = sig * 31 + v.field_cursor + 256 * uint64_t(v.duel_raw[2]);
	sig = sig * 31 + uint64_t(v.side) + 4 * uint64_t(v.turn);
	sig = sig * 31 + uint64_t(v.px) + 4096 * uint64_t(v.py) + (v.town_map ? 1u << 24 : 0);
	if (sig != m_sig) {
		m_sig = sig;
		m_stable = 0;
	} else {
		++m_stable;
	}

	// A duel runs as scene task 0x4380 with live player records; it starts with the
	// first battle text and ends when the scene task changes (the result screen
	// "GameSet" is a picture, so the result is read from the last HP values).
	const bool duel_text = (v.text_id >= 1000 && v.text_id <= txt::kLastBattleText);
	const bool duel_scene = v.scene_task == ram::kDuelSceneTask && v.duel_plausible();
	if (duel_text && duel_scene && !m_in_duel) {
		m_in_duel = true;
		m_scripted = false;
		m_turn = TurnMemory{};
		m_counter_key = -1;
		m_duel_turns = 0;
		logf("duel start: me hp %d, opp hp %d", v.me.hp, v.opp.hp);
	}
	if (m_in_duel && duel_scene) {
		// "<name> の援護!" in our turn: the one support of the turn is used (a
		// character card played onto a partner supports it without asking).
		if (v.side == 0 && v.text_id == txt::kSupportDone)
			m_turn.support_done = true;
		m_last_me_hp = v.me.hp;
		m_last_opp_hp = v.opp.hp;
		m_duel_turns = std::max(m_duel_turns, v.turn);
	}
	m_out_of_duel = (m_in_duel && !duel_scene) ? m_out_of_duel + 1 : 0;
	if (m_in_duel && m_out_of_duel > 60) {
		m_in_duel = false;
		const char *res = m_last_opp_hp <= 0 ? "WON" : m_last_me_hp <= 0 ? "LOST" : "ENDED";
		if (m_last_opp_hp <= 0)
			++m_duels_won;
		else if (m_last_me_hp <= 0)
			++m_duels_lost;
		char b[200];
		std::snprintf(b, sizeof b, "frame %llu: duel %s after %d turns (me hp %d, opp hp %d)",
		              static_cast<unsigned long long>(frame), res, m_duel_turns, m_last_me_hp, m_last_opp_hp);
		m_events.push_back(b);
		logf("%s", b);
		if (m_duels_won + m_duels_lost >= m_opt.max_duels)
			m_done = true;
	}
	if (v.text_id >= 0 && !(v.menu_up && v.text_id == v.menu_id) && v.text_id != m_last_prompt && duel_text)
		m_last_prompt = v.text_id;

	note_milestones(v);
	if ((m_opt.duel_only && m_scripted) || frame < m_opt.after)
		return scripted;

	// Any change of the text after an A ends its "still up" window.
	if (v.text_ptr != m_a_ptr)
		m_a_ptr = 0xFFFFFFFF;
	if (m_stable < kSettle)
		return 0;

	if (m_in_duel && duel_scene) {
		const Ctx c = classify(v);
		m_cur_ptr = v.text_ptr;
		m_cur_ctx = int(c);
		// Every cursor the screen may use: an A with any of them moved is a new A.
		m_cur_cursor = v.menu_cursor + 8 * v.field_cursor + 2048 * v.duel_raw[2] + (v.list_index << 20) +
		               ((v.target_cursor & 7) << 28);
		if (c == Ctx(m_a_ctx) && v.text_ptr == m_a_ptr && m_cur_cursor == m_a_cursor && frame - m_a_frame < 240)
			return 0;
		if (c != Ctx::Message && c != Ctx::None) {
			if (decide_duel(mem, v, c))
				return m_hold-- > 0 ? m_pad : 0;
		}
		// Messages page with A once they have stood a while.
		// The seed varies this wait too (see the dialogue wait in decide_story).
		if (c == Ctx::Message && m_stable >= kMessageWait + int((m_opt.seed + 4) % 5)) {
			press(BTN_A);
			return m_hold-- > 0 ? m_pad : 0;
		}
		return 0;
	}

	// Outside duels: story screens, the town map, dialogue.
	m_cur_ptr = v.text_ptr;
	m_cur_ctx = 100 + (v.town_map ? 1 : 0);
	m_cur_cursor = v.menu_cursor;
	if (frame < m_opt.after)
		return scripted;
	if (decide_story(mem, v))
		return m_hold-- > 0 ? m_pad : 0;
	return 0;
}

std::string PolicyBot::report() const
{
	std::string r = "bot: duels won " + std::to_string(m_duels_won) + ", lost " + std::to_string(m_duels_lost) + "\n";
	for (const std::string &e : m_events)
		r += "  " + e + "\n";
	return r;
}

} // namespace

std::unique_ptr<Bot> make_policy_bot(const PolicyOptions &opt, std::FILE *log)
{
	return std::make_unique<PolicyBot>(opt, log);
}

} // namespace cf2bot
