// SPDX-License-Identifier: MIT
#include "deck.h"

#include <algorithm>
#include <vector>

namespace cf2bot {

namespace {

// Action/reaction cards the duel code plays (duel.cpp), with a rough worth.
struct Known { int card, value; };
constexpr Known kKnownCards[] = {
	{ 334, 900 },  // くにうみのホコ: 500 damage to the opponent
	{ 393, 850 },  // Cハンティング (RE): KO every attacker of 800 BP or more
	{ 338, 650 },  // セラフィックW: KO every character of 500 BP or more
	{ 340, 600 },  // めっさつ: KO every character
	{ 333, 550 },  // メガクラッシュ: 500 damage to every character
	{ 392, 500 },  // Gファントム (RE): KO a united attacker
	{ 375, 450 },  // ヒメのわがまま: every character's BP becomes 200
	{ 332, 700 },  // しゅりゅうだん: 300 damage to the opponent
	{ 344, 150 },  // きあいだ!: 5 SP (SP piles up unused anyway)
	{ 329, 600 },  // えんごしゃげき: 300 damage to a character
	{ 337, 450 },  // ダブルKO: KO one own and one opponent character (two targets; below バカンス, wave 10)
	{ 387, 600 },  // ロボットパンチ (RE): 300 damage to an attacker
	{ 350, 550 },  // かくせい: +300 BP
	{ 399, 550 },  // バカンス (RE): +300 BP
	{ 352, 500 },  // ショータイム: +200 BP to all
	{ 342, 450 },  // いのり: 500 HP
	{ 394, 450 },  // せいえん (RE): 500 HP
	{ 348, 400 },  // まねきネコ: draw 2
	{ 321, 350 },  // ファイト!: unfreeze
	{ 385, 350 },  // しっかりせんか (RE): unfreeze
	{ 322, 300 },  // でんこうせっか
	{ 381, 300 },  // えんごこうげき: 100 damage
};
constexpr int kMaxCharacters = 40;
constexpr int kMaxSupportCards = 10;

} // namespace

int deck_value(int card, const CardTable &cards)
{
	const CardInfo &c = cards[card];
	if (c.kind == CardKind::Character) {
		int v = c.bp + 30 * c.sp;
		// Passive (●) abilities always work for us; others are not used by the bot.
		if (c.ability_kind == 2)
			v += 50;
		// ■ abilities the duel code plays (choose_ability: effects 1-3 hit a character).
		if (c.ability_kind == 1 && c.ability_effect >= 1 && c.ability_effect <= 3)
			v += 300;
		// Eチェイサー (effect 17, wave 10): a field clearer the bot can use.
		if (c.ability_kind == 1 && c.ability_effect == 17)
			v += 200;
		return std::max(v, 1);
	}
	for (const Known &k : kKnownCards)
		if (k.card == card)
			return k.value;
	return 0;
}

CardCounts plan_deck(const CardCounts &owned, const CardTable &cards)
{
	CardCounts deck{};
	struct Cand { int card, value; bool character; };
	std::vector<Cand> chars, support, rest;
	for (int n = 1; n < kCardSlots; ++n) {
		if (owned[size_t(n)] <= 0)
			continue;
		const int v = deck_value(n, cards);
		if (cards[n].kind == CardKind::Character)
			chars.push_back({ n, v, true });
		else if (v > 0)
			support.push_back({ n, v, false });
		else
			rest.push_back({ n, 0, false });
	}
	auto by_value = [](const Cand &a, const Cand &b) {
		return a.value != b.value ? a.value > b.value : a.card < b.card;
	};
	std::sort(chars.begin(), chars.end(), by_value);
	std::sort(support.begin(), support.end(), by_value);
	int total = 0;
	auto take = [&](const std::vector<Cand> &list, int limit) {
		for (const Cand &c : list) {
			while (deck[size_t(c.card)] < owned[size_t(c.card)] && total < kDeckSize && limit > 0) {
				++deck[size_t(c.card)];
				++total;
				--limit;
			}
		}
	};
	take(chars, kMaxCharacters);
	take(support, kMaxSupportCards);
	// Fewer than 40 characters or 10 known cards: fill with the rest, characters first.
	take(chars, kDeckSize);
	take(support, kDeckSize);
	take(rest, kDeckSize);
	return deck;
}

} // namespace cf2bot
