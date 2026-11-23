// SPDX-License-Identifier: MIT
// cf2-game-tests: ROM-free unit tests of readable game code (src/game/) whose
// behaviour can be pinned without the cartridge: the display queue's map
// addresses, the number formatter, CPU flag helpers, the dialogue queue API and
// task record release. Expected values are worked out by hand from the
// disassembly (docs/notes-game.md, 2026-11-22).
#include "game/dialogue.h"
#include "game/display.h"
#include "game/layout.h"
#include "game/layout_cards.h"
#include "game/regs.h"
#include "game/screens.h"
#include "game/task.h"

#include <cstdio>
#include <vector>

using namespace cf2::game;

namespace {

int g_failed = 0, g_run = 0;
#define CHECK(c)                                                                \
	do {                                                                        \
		++g_run;                                                                \
		if (!(c)) {                                                             \
			++g_failed;                                                         \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);            \
		}                                                                       \
	} while (0)

class MemBus final : public Bus {
public:
	MemBus() : m(0x10000, 0) {}
	uint8_t read8(uint32_t a) override { return m[a & 0xFFFF]; }
	void write8(uint32_t a, uint8_t v) override { m[a & 0xFFFF] = v; }
	std::vector<uint8_t> m;
};

void test_map_address()
{
	using namespace display;
	CHECK(map_address(0, 0, 0) == 0x9000);
	CHECK(map_address(31, 0, 0) == 0x903E);
	CHECK(map_address(32, 0, 0) == 0x9000);  // the column is taken modulo 32
	CHECK(map_address(0, 1, 0) == 0x9040);
	CHECK(map_address(5, 3, PLANE2) == 0x98CA);
	MemBus b;
	b.write16(kScrollPlane1, 0x0008);  // x scroll 8: one cell
	CHECK(scrolled(b, 0x9000, SCROLLED) == 0x9002);
	CHECK(scrolled(b, 0x903E, SCROLLED) == 0x9000);  // wraps within the row
	b.write16(kScrollPlane1, 0x1000);  // y scroll 16: two rows
	CHECK(scrolled(b, 0x97C0, SCROLLED) == 0x9040);  // wraps within the 2 KiB map
}

void test_fill_queue()
{
	using namespace display;
	MemBus b;
	b.write16(kWritePtr, kQueue);
	CHECK(fill(b, 2, 3, 4, 1, 0x0209, SCROLLED));
	CHECK(b.read16(kWritePtr) == kQueue + 8);
	CHECK(b.read8(kCount) == 1);
	CHECK(b.read8(kQueue) == FILL);
	CHECK(b.read8(kQueue + 1) == 0x90);
	CHECK(b.read16(kQueue + 2) == 0x90C4);
	CHECK(b.read8(kQueue + 4) == 4 && b.read8(kQueue + 5) == 1);
	CHECK(b.read16(kQueue + 6) == 0x0209);
	CHECK((b.read8(kLock) & 0x80) == 0);
	b.write16(kWritePtr, kQueueLast);  // the last place a command may start
	CHECK(fill(b, 0, 0, 1, 1, 1, 0));
	CHECK(b.read8(kCount) == 2);
	b.write8(kCount, 1);
	b.write16(kWritePtr, kQueueLast + 1);  // full: nothing drawn
	CHECK(!fill(b, 0, 0, 1, 1, 1, 0));
	CHECK(b.read8(kCount) == 1);
	b.write16(kWritePtr, kQueue + 8);  // (the queue check comes first even when drawing at once)
	fill_run(b, 0, 0, 3, 1, 0x0010, NOW);  // drawn at once: 0x10, 0x11, 0x12
	CHECK(b.read16(0x9000) == 0x10 && b.read16(0x9002) == 0x11 && b.read16(0x9004) == 0x12);
}

void test_number_text()
{
	MemBus b;
	CHECK(screens::number_text(b, 0x6000, 42, 2, true) == 0x6002);
	CHECK(b.read8(0x6000) == 0x34 && b.read8(0x6001) == 0x32 && b.read8(0x6002) == 0);
	screens::number_text(b, 0x6000, 7, 2, true);
	CHECK(b.read8(0x6000) == 0x40 && b.read8(0x6001) == 0x37);  // leading blank 0x40
	screens::number_text(b, 0x6000, 5, 3, false);
	CHECK(b.read8(0x6000) == 0x20 && b.read8(0x6001) == 0x20 && b.read8(0x6002) == 0x15);  // small digits
	screens::number_text(b, 0x6000, 65535, 5, true);
	CHECK(b.read8(0x6000) == 0x36 && b.read8(0x6004) == 0x35 && b.read8(0x6005) == 0);
	screens::number_text(b, 0x6000, 1000, 2, true);  // only the last 2 characters
	CHECK(b.read8(0x6000) == 0x30 && b.read8(0x6001) == 0x30);
}

void test_flags()
{
	CHECK(flags_cp<uint8_t>(0, 0, 1) == (FLAG_S | FLAG_H | FLAG_N | FLAG_C));
	CHECK(flags_cp<uint8_t>(0, 5, 5) == (FLAG_Z | FLAG_N));
	CHECK(flags_cp<uint8_t>(0, 0x80, 1) == (FLAG_H | FLAG_V | FLAG_N));
	CHECK(flags_cp<uint16_t>(0x28, 0x0010, 0x0020) == (0x28 | FLAG_S | FLAG_N | FLAG_C));
	CHECK(flags_bit(FLAG_C, false) == (FLAG_C | FLAG_Z | FLAG_H));
	CHECK(flags_bit(FLAG_N, true) == FLAG_H);
}

void test_say()
{
	MemBus b;
	dialogue::Vars v(b);
	v.default_mode = 0x15;  // open 1, close 4, reveal 0x10
	for (int i = 0; i < 8; ++i)
		CHECK(dialogue::say(b, uint16_t(100 + i)));
	CHECK(!dialogue::say(b, 200));  // 8 queued: refused
	CHECK(b.read16(0x4140) == 100 && b.read16(0x414E) == 107);
	CHECK(b.read8(0x411C) == 8 && b.read16(0x411A) == 0);
	b.write8(0x411C, 0);
	CHECK(dialogue::say(b, 300, 0xC2));  // open field given; close, reveal from the default
	CHECK(v.mode == (0xC2 | 0x04 | 0x10));
	v.flags = dialogue::PROMPT_UP;
	CHECK(!dialogue::answer_is(b, 1).ready);
	v.flags = 0;
	v.answer = 2;
	CHECK(dialogue::answer_is(b, 2).ready && dialogue::answer_is(b, 2).equal && !dialogue::answer_is(b, 1).equal);
}

void test_free_record()
{
	MemBus b;
	// head 0x4000 <-> 0x4380 (big pool) <-> tail 0x4040
	b.write16(0x4006, 0x4380);
	b.write16(0x4384, 0x4000);
	b.write16(0x4386, 0x4040);
	b.write16(0x4044, 0x4380);
	b.write8(0x438A, task::TaskRecord::BIG);
	b.write16(0x4FC0, 0x1E);  // give-back index at the ring's last slot
	b.write8(0x4FC9, 3);
	Regs r;
	r.xiz = 0x4380;
	task::free_record(b, r);
	CHECK(b.read16(0x4006) == 0x4040 && b.read16(0x4044) == 0x4000);  // unlinked
	CHECK(b.read16(0x4F80 + 0x1E) == 0x4380);                          // back in the ring
	CHECK(b.read16(0x4FC0) == 0);                                      // index wrapped
	CHECK(b.read8(0x4FC9) == 2);
	CHECK(r.xhl == 0x4F9E && r.xde == 0x4040);
	CHECK((r.f & (FLAG_Z | FLAG_C)) == FLAG_Z);  // cp 0x20,0x20
}

// The layout table: ROM values (the prompt records 0x2061B2-0x2061E1 and
// 0x206356-0x206379, the card list records 0x251F1A-0x251F43), checks, loading.
void test_layout()
{
	using namespace layout;
	for (size_t i = 0; i < fields().size(); ++i)
		CHECK(fields()[i].id == Id(i));  // get() indexes fields() by id
	CHECK(get(YES_X) == 5 && get(NO_X) == 10 && get(ALT_YES_X) == 2 && get(ALT_NO_X) == 7 && get(CHOICE_X) == 2);
	CHECK(get(LIST_TOP) == 3 && get(LIST_KIND_X) == 2 && get(LIST_NAME_X) == 3 && get(LIST_NAME_TILES) == 8 &&
	      get(LIST_COUNT_X) == 13);
	CHECK(display::record_address(3, 3) == 0x90C6 && display::record_address(13, 3) == 0x90DA &&
	      display::record_address(2, 3) == 0x90C4);
	Table t;
	CHECK(!t.any_changed() && t.check(nullptr));
	std::string err;
	CHECK(!t.set("prompt.yes_no.nope", 3, &err) && !err.empty());
	CHECK(!t.set("card_list.name.tiles", 17, &err));  // more than the 16 tiles per row the cells can take
	CHECK(t.set("card_list.name.tiles", 6, &err) && t.changed(LIST_NAME_TILES));
	CHECK(t.set("prompt.yes_no.no_x", 4, nullptr) && !t.check(nullptr));  // no left of yes
	t.reset();
	CHECK(t.set("card_list.count.x", 9, nullptr) && !t.check(nullptr));    // count over the name
	t.reset();
	l10n::Json doc;
	CHECK(l10n::parse_json("{\"prompt.yes_no.yes_x\": 3, \"card_list.name.x\": 4, \"card_list.name.tiles\": 7}", doc, &err));
	CHECK(t.load(doc, &err) && t.get(YES_X) == 3 && t.get(LIST_NAME_X) == 4 && t.get(LIST_NAME_TILES) == 7);
	Table u;
	CHECK(l10n::parse_json("{\"prompt.yes_no.yes_x\": 3, \"prompt.yes_no.no_x\": 2}", doc, &err));
	CHECK(!u.load(doc, &err) && !u.any_changed());  // all or nothing
	CHECK(l10n::parse_json("{\"prompt.choice.x\": 2.5}", doc, &err));
	CHECK(!u.load(doc, &err));
	set_active(&t);
	CHECK(get(YES_X) == 3);
	set_active(nullptr);
	CHECK(get(YES_X) == 5);
}

// Opcode 8 without text (0x200DCD): the queued command as the card list's names
// record 0x251F28 queues it.
void test_panel()
{
	using namespace display;
	MemBus b;
	b.write16(kWritePtr, kQueue);
	CHECK(panel(b, PLANE2, 0x90C6, 8, 0x40, 0x0360));
	CHECK(b.read8(kQueue) == 8 && b.read8(kQueue + 1) == 0x80 && b.read16(kQueue + 2) == 0x98C6);
	CHECK(b.read8(kQueue + 4) == 8 && b.read8(kQueue + 5) == 8 && b.read16(kQueue + 6) == 0x0360);
	CHECK(b.read16(kWritePtr) == kQueue + 8 && b.read8(kCount) == 1);
	CHECK(panel(b, 0, 0x90C4, 1, 8, 0x21E0) && b.read8(kQueue + 13) == 8);  // 1 x 8: 8 rows
	CHECK(panel(b, PLANE2, 0x90DA, 5, 0x28, 0x03A0) && b.read8(kQueue + 21) == 8);
	b.write16(kWritePtr, kQueueLast + 2);
	CHECK(!panel(b, 0, 0x9000, 1, 1, 0) && b.read8(kCount) == 3);
}

// The card screens' fields (layout_cards.h, cards worker wave 6): ROM values
// from the records 0x21961F (hand list) and 0x24E67C-0x24E6B4 (card viewer).
void test_card_layout()
{
	using namespace layout;
	CHECK(get(HAND_NAME_X) == 3 && get(HAND_TOP) == 3 && get(HAND_NAME_TILES) == 8);
	CHECK(get(VIEW_KIND_X) == 1 && get(VIEW_ABILITY_X) == 2 && get(VIEW_ABILITY_Y) == 13 &&
	      get(VIEW_ABILITY_TILES) == 8);
	CHECK(get(VIEW_TEXT_X) == 1 && get(VIEW_TEXT_Y) == 15 && get(VIEW_TEXT_COLS) == 18 && get(VIEW_TEXT_ROWS) == 3);
	CHECK(fields().size() == size_t(CARD_FIELDS_END));
	Table t;
	CHECK(t.check(nullptr));
	CHECK(t.set("card_view.text.rows", 4, nullptr) && !t.check(nullptr));  // 72 tiles: the area has 54
	CHECK(t.set("card_view.text.cols", 13, nullptr) && t.check(nullptr));  // 52
	t.reset();
	CHECK(t.set("card_view.ability.tiles", 11, nullptr) && t.check(nullptr));
	CHECK(!t.set("card_view.ability.tiles", 12, nullptr));  // tile 0xAC is the kind icon
	CHECK(t.set("hand.name.x", 13, nullptr) && !t.check(nullptr));  // 13 + 8 > 20
	t.reset();
	// wide card names: 12 tiles fit between the kind icon and the count
	CHECK(t.set("card_list.name.tiles", 12, nullptr) && t.set("card_list.count.x", 15, nullptr) && t.check(nullptr));
	CHECK(t.set("card_list.count.x", 14, nullptr) && !t.check(nullptr));
	// (wave 7) the card shop / trade machine list: ROM values from records 0x252D2E-0x252D65
	CHECK(get(SHOP_KIND_X) == 2 && get(SHOP_NAME_X) == 3 && get(SHOP_NAME_TILES) == 8 && get(SHOP_COUNT_X) == 13 &&
	      get(SHOP_COPIES_X) == 16);
	t.reset();
	CHECK(t.set("card_shop.name.tiles", 12, nullptr) && !t.check(nullptr));  // 3 + 12 runs into the count at 13
	CHECK(t.set("card_shop.count.x", 15, nullptr) && t.check(nullptr));      // names 3-14, count 15-19
	CHECK(t.set("card_shop.copies.x", 14, nullptr) && !t.check(nullptr));    // the copies at 14 overlap the name
	CHECK(t.set("card_shop.copies.x", 17, nullptr) && t.check(nullptr));
	CHECK(!t.set("card_shop.name.tiles", 13, nullptr));  // 5 rows x 13 reach the count tiles 0x1A0
	CHECK(t.set("card_shop.name.x", 4, nullptr) && !t.check(nullptr));      // 4-15 overlaps the count at 15
	// the deck building button bar's cursor (descriptor 0x249CFF: (16, 8) pixels, step 6)
	CHECK(get(DECK_BAR_CURSOR_X) == 2 && get(DECK_BAR_CURSOR_Y) == 1 && get(DECK_BAR_CURSOR_STEP) == 6);
	t.reset();
	CHECK(t.set("deck_bar.cursor.step", 9, nullptr) && !t.check(nullptr));  // third cursor at 20
	CHECK(t.set("deck_bar.cursor.x", 1, nullptr) && t.check(nullptr));      // at 19
}

} // namespace

int main()
{
	test_map_address();
	test_fill_queue();
	test_number_text();
	test_flags();
	test_say();
	test_free_record();
	test_layout();
	test_panel();
	test_card_layout();
	std::printf("cf2-game-tests: %d checks, %d failed\n", g_run, g_failed);
	return g_failed ? 1 : 0;
}
