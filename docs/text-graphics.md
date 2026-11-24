# Text drawn as pictures, override packs and name entry

What a language pack needs beyond plain text (docs/l10n.md): the lettering the game
draws as graphics, a way to replace those graphics, and a name entry screen that is not
tied to the Japanese character grid. Evidence and methods: `docs/notes-gfx.md`. Formats
of the ROM's graphics: `docs/formats.md`.

Nothing here contains ROM data: the inventory lists addresses, sizes and where an item is
seen. The pictures themselves are exported from the user's own cartridge into `work/`.

## Inventory

`tools/gfx/text_graphics.json` lists 189 items. The table below is generated from it by
`tools/gfx/inventory_md.py` after `tools/gfx/export_text_graphics.py` has run.

| Kind | Items | What |
|---|---|---|
| heading | 16 | the screen title in the top bar (MAIN MENU, CARD BATTLE, DATA SAVE, RARITY D / C, ...) |
| button | 24 | the large menu buttons: 12 Japanese, and the highlighted forms (cursor on it) of all 12 |
| bubble | 11 | the help bubbles of the main, battle and deck-work menus: three lines of Japanese each, drawn as pictures, not text |
| banner | 33 | duel and result banners (Set up, first select, 1st/2nd Attack, NEXT TURN CHANGE, K.O., WINNER, LOSER, GameSet, GET, BATTLE START, ACTION, REACTION, credits blocks), the trade machine's SEARCHING, CARD, OUT PUT ! |
| label | 48 | small labels (BP/UP, CABLE, ALBUM, NORMAL, STEP 1-7 titles, tabs SNK/CAP/AC/RE, trade machine labels, ...), most of them only in the ROM |
| sign | 30 | the place label baked into each story background, the 13 town map place labels, the two signs in the town map's art, signs in backgrounds |
| screen | 8 | whole menu backgrounds with lettering in them (ARE YOU READY?, LET'S BATTLE!, GET A DECK?, CHOICE, DATA SAVE panel, the trade machine's VS.NET grid) |
| logo | 11 | title logo, card back, SNK logo, VS marks, EXPAND EDITION, the trade machine |
| font | 5 | ROM font glyphs that are lettering: BP SP UP, HP, SP, rarity badges S A B C D, coloured digits, and glyph 0x2D (ー) that the card lists draw themselves as the "no BP" dash |
| icon | 3 | AC and NEW tags, the rarity letter icon |

By language: Japanese 66, English 94, both 14, language-neutral 15. By source: 116 seen on
a screen sample, 15 story backgrounds (read from the ROM's background maps), 2 rectangles of
the town map (background 16, read from its ROM map, `tools/gfx/town_map.py`), 5 groups of
font glyphs, 11 tile runs whose layout is known (the town map place labels: 8 x 2 sprites,
palette 0x14A), 40 tile runs not matched on any sample (most belong to screens no input
script reaches yet: link play, endings and credits, status screens; NAME is on the name
entry screen but was not matched there; see notes-gfx.md).

Japanese lettering that every language pack must replace: the title logo's game name,
the 12 menu buttons and their 12 highlighted forms (the deck-work menu's plain Card menu
and highlighted Give / Receive a card sampled by `deck_work_lit`, wave 10), the 11 help
bubbles, the 7 tutorial step titles, the two kanji of the 1st/2nd Attack banners, the 16
background place labels, the town map's 13 place labels (10 Japanese, 2 mixed, 1 English)
and its katakana sign (`town.sign_shop`), the dash glyph `font.dash`, and one ROM-only
label. English lettering (headings, banners, labels) can stay for an English pack and needs
replacing for others.

Columns: **ROM** = the item's tiles, `[first, end)` ROM file offsets (CPU address =
offset + 0x200000). **Where** = the `tests/inputs` script and 0-based frame of a screen
that shows it (`tools/gfx/scan_all.sh` writes that sample; `cf2-gfx-scan --dump-at` makes
any frame). **Size** = the exported picture. **Layer**: p1/p2 scroll planes, spr sprites.
**Palettes**: the game's palette numbers (colours at ROM 0x070000 + 8 * number).

| Id | Lettering | Lang | ROM | Where (script/frame or source) | Size px | Layer | Palettes |
|---|---|---|---|---|---|---|---|
| `title.logo` | title screen: Japanese game title in katakana, SNK vs. CAPCOM, EXPAND EDITION, copyright lines | mixed | 0x0A60C3-0x0A7033 | bot_shop 20 | 160x128 | p1,p2 | p1:1D6 p1:1D7 p1:1D8 p1:1D9 p1:1DA p1:1DB p1:1DC p1:1DD p1:1DE p2:1C6 p2:1C7 p2:1C8 p2:1C9 p2:1CA p2:1CB p2:1CC |
| `title.press_a` | PRESS A BUTTON (blinking sprites) | en | 0x0D7A9E-0x0D7B4E | bot_shop 20 | 88x8 | spr | spr:111 |
| `head.main_menu` | MAIN MENU | en | 0x0AF1A2-0x0AF280 | free_battle_win 260 | 56x8 | p1 | p1:110 |
| `head.battle` | BATTLE | en | 0x0C4C9F-0x0C4CDF | free_battle_win 585 | 32x8 | p1 | p1:110 |
| `head.card_battle` | CARD BATTLE | en | 0x0D2EE8-0x0D2F68 | free_battle_win 1745 | 64x8 | p1 | p1:110 |
| `head.deck_work` | DECK WORK | en | 0x0C4B83-0x0C4BF3 | deck_save 47440 | 56x8 | p1 | p1:110 |
| `head.card_menu` | CARD MENU | en | 0x0AF466-0x0AF4D6 | glossary_options 8060 | 56x8 | p1 | p1:110 |
| `head.card_album` | CARD ALBUM | en | 0x0AF2EC-0x0AF3DA | glossary_options 8815 | 64x8 | p1 | p1:110 |
| `head.data_save` | DATA SAVE | en | 0x0A88BD-0x0A896B | reload 655 | 56x8 | p1 | p1:110 |
| `head.option_menu` | OPTION MENU | en | 0x0BBC66-0x0BBCE6 | reload 2465 | 64x8 | p1 | p1:110 |
| `head.tutorial` | TUTORIAL | en | 0x0C4A87-0x0C4AE7 | tutorial 830 | 48x8 | p1 | p1:110 |
| `head.deck_select` | DECK SELECT | en | 0x09F354-0x09F402 | bot_shop 2765 | 56x8 | spr | spr:110 |
| `head.card_get` | CARD GET | en | 0x0AEF3C-0x0AEFDA | bot_shop 10010 | 48x8 | p1 | p1:110 |
| `head.card_shop` | CARD SHOP | en | 0x0AF076-0x0AF0E6 | bot_shop 92165 | 56x8 | spr | spr:110 |
| `head.rarity` | RARITY D (card shop) | en | 0x0C5C95-0x0C5DF5 | bot_shop 92165 | 88x16 | p1 | p1:236 |
| `head.rarity_c` | RARITY C (Kido's want list, C page) | en | 0x0BEE7C-0x0BEFDC | bot_trade7 5025 | 88x16 | p1 | p1:237 |
| `menu.main` | main menu background: ARE YOU READY?, EXPAND EDITION, four small Japanese buttons (Story, Battle, Deck work, Save) | mixed | 0x0BB63F-0x0BBADF | free_battle_win 260 | 160x144 | p2 | p2:186 p2:187 p2:188 |
| `menu.battle` | battle menu background: LET'S BATTLE!, EXPAND EDITION, five small Japanese buttons | mixed | 0x0C5221-0x0C56A1 | free_battle_win 585 | 160x144 | p2 | p2:196 p2:197 p2:198 |
| `menu.deck_work` | deck work background: GET A DECK?, EXPAND EDITION, three small Japanese buttons | mixed | 0x0C3349-0x0C37B9 | deck_save 47440 | 160x144 | p2 | p2:19A p2:19B p2:19C |
| `menu.data_save` | DATA SAVE panel labels CPU, CABLE, TIME, ALBUM, BACK-UP and EXPAND EDITION (vertical) | en | 0x0C56BB-0x0C593B | reload 655 | 96x96 | p2 | p2:18E p2:18F p2:190 p2:191 |
| `menu.deck_work_art` | deck work portrait strip with GET and EXPAND EDITION (vertical) | en | 0x0B0AE8-0x0B10AE | deck_save 47440 | 64x96 | p1,spr | p1:2C0 p1:2C1 p1:2C2 p1:2C3 p1:2C4 p1:2C5 p1:2C6 spr:2B8 spr:2B9 spr:2BA spr:2BB spr:2BC |
| `btn.story` | main menu button: Story (katakana) | ja | 0x0C9893-0x0C9A31 | glossary_options 535 | 88x16 | p1 | p1:256 |
| `btn.battle` | main menu button: Battle (katakana) | ja | 0x0C9C89-0x0C9E27 | free_battle_win 260 | 88x16 | p1 | p1:256 |
| `btn.deck_work` | main menu button: Deck work (katakana) | ja | 0x0BF036-0x0BF1D4 | free_battle_win 260 | 88x16 | p1 | p1:256 |
| `btn.save` | main menu button: Save (katakana) | ja | 0x0C0B93-0x0C0D31 | free_battle_win 260 | 88x16 | p1 | p1:256 |
| `btn.story_lit` | main menu button Story, highlighted (cursor on it): its tiles are made at run time, not in the ROM; keyed by position (the button's map cells), so the same tiles elsewhere are not this item | ja | made at run time | deck_save 47300 | 88x16 | p1 | p1:257 |
| `btn.battle_lit` | main menu button Battle, highlighted (cursor on it): tiles made at run time, keyed by position | ja | made at run time | deck_save 47325 | 88x16 | p1 | p1:257 |
| `btn.deck_work_lit` | main menu button Deck work, highlighted (cursor on it): tiles made at run time, keyed by position | ja | made at run time | deck_save 47360 | 88x16 | p1 | p1:257 |
| `btn.save_lit` | main menu button Save, highlighted (cursor on it): tiles made at run time, keyed by position | ja | made at run time | reload 605 | 88x16 | p1 | p1:257 |
| `btn.free_battle_lit` | battle menu button Free battle, highlighted (cursor on it): tiles made at run time, keyed by position | ja | made at run time | glossary_options 585 | 88x16 | p1 | p1:257 |
| `btn.link_exhibition_lit` | battle menu button Link exhibition, highlighted (cursor on it): tiles made at run time, keyed by position | ja | made at run time | glossary_options 715 | 88x16 | p1 | p1:257 |
| `btn.link_deathmatch_lit` | battle menu button Link deathmatch, highlighted (cursor on it): tiles made at run time, keyed by position | ja | made at run time | glossary_options 750 | 88x16 | p1 | p1:257 |
| `btn.tutorial_lit` | battle menu button Tutorial, highlighted (cursor on it): tiles made at run time, keyed by position | ja | made at run time | glossary_options 785 | 88x16 | p1 | p1:257 |
| `btn.glossary_lit` | battle menu button Glossary, highlighted (cursor on it): tiles made at run time, keyed by position | ja | made at run time | glossary_options 815 | 88x16 | p1 | p1:257 |
| `btn.card_menu_lit` | deck work menu button Card menu (katakana, above Give a card), highlighted; its plain form was never sampled (cursor on it): tiles made at run time, keyed by position | ja | made at run time | deck_save 47440 | 88x16 | p1 | p1:257 |
| `btn.card_menu` | deck work button: Card menu (katakana カードメニュー), plain (cursor on another button) | ja | 0x0D609D-0x0D61FD | deck_work_lit 1650 | 88x16 | p1 | p1:256 |
| `btn.give_card_lit` | deck work menu button Give a card (カードをあげる), highlighted (cursor on it): tiles made at run time, keyed by position | ja | made at run time | deck_work_lit 1650 | 88x16 | p1 | p1:257 |
| `btn.receive_card_lit` | deck work menu button Receive a card (カードをもらう), highlighted (cursor on it): tiles made at run time, keyed by position | ja | made at run time | deck_work_lit 1880 | 88x16 | p1 | p1:257 |
| `btn.free_battle` | battle menu button: Free battle (katakana) | ja | 0x0A0D30-0x0A0ECE | glossary_options 715 | 88x16 | p1 | p1:256 |
| `btn.link_exhibition` | battle menu button: Link exhibition (second row; not read) | ja | 0x0C1526-0x0C1686 | glossary_options 585 | 88x16 | p1 | p1:256 |
| `btn.link_deathmatch` | battle menu button: Link deathmatch (kanji + katakana) | ja | 0x0D9920-0x0D9B26 | free_battle_win 585 | 88x16 | p1 | p1:256 |
| `btn.tutorial` | battle menu button: Tutorial (katakana) | ja | 0x0C94BD-0x0C961D | free_battle_win 585 | 88x16 | p1 | p1:256 |
| `btn.glossary` | battle menu button: Glossary (kanji) | ja | 0x0C41FA-0x0C435A | free_battle_win 585 | 88x16 | p1 | p1:256 |
| `btn.give_card` | deck work button: Give a card (kana) | ja | 0x0BB333-0x0BB493 | deck_save 47440 | 88x16 | p1 | p1:256 |
| `btn.receive_card` | deck work button: Receive a card (kana) | ja | 0x0C1F80-0x0C20E0 | deck_save 47440 | 88x16 | p1 | p1:256 |
| `bubble.0` | menu help bubble, 3 lines of Japanese (main menu: Story) | ja | 0x0CF1D9-0x0CF4D9 | free_battle_win 260 | 96x32 | p1 | p1:25A |
| `bubble.1` | menu help bubble (main menu: Battle) | ja | 0x0CF4D9-0x0CF7D9 | glossary_options 535 | 96x32 | p1 | p1:25A |
| `bubble.2` | menu help bubble (main menu: Deck work) | ja | 0x0CF7D9-0x0CFAD9 | reload 570 | 96x32 | p1 | p1:25A |
| `bubble.3` | menu help bubble (main menu: Save) | ja | 0x0CFAD9-0x0CFDD9 | reload 605 | 96x16 | p1 | p1:25A |
| `bubble.4` | menu help bubble (main menu, 4th variant) | ja | 0x0CFDD9-0x0D00D9 | reload 605 | 96x24 | p1 | p1:25A |
| `bubble.5` | menu help bubble (battle menu: Free battle) | ja | 0x0D00D9-0x0D03D9 | free_battle_win 585 | 96x32 | p1 | p1:25A |
| `bubble.6` | menu help bubble (battle menu: Link exhibition) | ja | 0x0D03D9-0x0D06D9 | glossary_options 715 | 96x32 | p1 | p1:25A |
| `bubble.7` | menu help bubble (battle menu: Link deathmatch) | ja | 0x0D06D9-0x0D09D9 | glossary_options 750 | 96x32 | p1 | p1:25A |
| `bubble.8` | menu help bubble (battle menu: Tutorial) | ja | 0x0D09D9-0x0D0CD9 | glossary_options 785 | 96x32 | p1 | p1:25A |
| `bubble.9` | menu help bubble (battle menu: Glossary) | ja | 0x0D0CD9-0x0D0FD9 | glossary_options 815 | 96x32 | p1 | p1:25A |
| `bubble.10` | menu help bubble (deck work) | ja | 0x0D0FD9-0x0D12D9 | deck_save 47440 | 96x32 | p1 | p1:25A |
| `tut.step1` | STEP 1 + Japanese title (build a deck), normal and highlighted | ja | 0x0D2AD9-0x0D2C39 | tutorial 830 | 96x16 | p1 | p1:297 |
| `tut.step2` | STEP 2 + Japanese title (battle start) | ja | 0x0D4330-0x0D44A0 | tutorial 830 | 96x16 | p1 | p1:296 |
| `tut.step3` | STEP 3 + Japanese title (using the hand) | ja | 0x0D490F-0x0D4A7F | tutorial 830 | 96x16 | p1 | p1:296 |
| `tut.step4` | STEP 4 + Japanese title (attack and counter) | ja | 0x0D4E7E-0x0D4FDE | tutorial 830 | 96x16 | p1 | p1:296 |
| `tut.step5` | STEP 5 + Japanese title (united attack) | ja | 0x0D812A-0x0D828A | tutorial 830 | 96x16 | p1 | p1:296 |
| `tut.step6` | STEP 6 + Japanese title (RE cards) | ja | 0x0D8679-0x0D87D9 | tutorial 830 | 96x16 | p1 | p1:296 |
| `tut.step7` | STEP 7 + Japanese title (deciding the winner) | ja | 0x0DA2F3-0x0DA453 | tutorial 830 | 96x16 | p1 | p1:296 |
| `choice.deck` | starter deck choice: CHOICE, SNK, CAPCOM | en | 0x0AFBA6-0x0AFDF6 | bot_shop 2765 | 104x72 | p2 | p2:192 |
| `choice.opponent` | free battle opponent choice: CHOICE frame, WIN label | en | 0x0BAD6C-0x0BB10C | free_battle_win 730 | 160x128 | p2 | p2:1A3 p2:1A4 |
| `choice.level` | NORMAL (opponent level) | en | 0x0AFF2C-0x0AFF8C | free_battle_win 730 | 48x8 | p1 | p1:110 |
| `data.album` | ALBUM (data save panel) | en | 0x0CF02F-0x0CF06F | reload 655 | 32x8 | p1 | p1:112 |
| `data.cable` | CABLE (data save panel) | en | 0x0D2E4C-0x0D2E8C | reload 655 | 32x8 | p1 | p1:112 |
| `data.name_plate` | CARD FIGHTER name plate (data save) | en | 0x0AE45D-0x0AE4FB | reload 655 | 48x8 | p1 | p1:0E4 |
| `duel.name_plate` | CARD FIGHTER name plate (duel, data save) | en | 0x0D5EB0-0x0D5F44 | reload 655 | 64x24 | p2 | p2:0E1 |
| `duel.battle_start` | BATTLE START strips scrolling across the VS screen | en | 0x0A2A14-0x0A2D24 | free_battle_win 1145 | 160x56 | p2 | p2:212 |
| `duel.vs_big` | large VS | neutral | 0x0D562E-0x0D5912 | free_battle_win 910 | 80x40 | p2 | p2:126 |
| `duel.vs` | VS (sprites) | neutral | 0x0B2EE0-0x0B2FD0 | free_battle_win 955 | 64x16 | spr | spr:127 |
| `duel.vs_start` | VS with START above it | en | 0x0C9AED-0x0C9B6D | free_battle_win 1005 | 126x32 | spr | spr:127 |
| `duel.vs_mark` | VS mark with 1ST label | neutral | 0x0AB6EA-0x0AB76A | free_battle_win 1005 | 48x64 | spr | spr:127 |
| `duel.setup` | Set up | en | 0x09F780-0x09F8C0 | free_battle_win 1250 | 80x16 | p2 | p2:212 |
| `duel.first_select` | first select | en | 0x0C6231-0x0C63F1 | free_battle_win 1380 | 112x16 | p2 | p2:212 |
| `duel.first_attack` | two kanji (first move) + 1st.Attack | mixed | 0x0B2786-0x0B29D6 | free_battle_win 1630 | 80x32 | p1 | p1:213 |
| `duel.first_attack_b` | the same, second copy | mixed | 0x0B3032-0x0B3282 | story_duel2 3765 | 80x32 | p1 | p1:213 |
| `duel.second_attack` | two kanji (second move) + 2nd.Attack | mixed | 0x0BCD0F-0x0BCF6F | free_battle_win 1630 | 80x32 | p1 | p1:213 |
| `duel.second_attack_b` | the same, second copy | mixed | 0x0D6691-0x0D690D | story_duel2 3765 | 112x56 | p1 | p1:040 p1:213 |
| `duel.next_turn` | NEXT + TURN CHANGE | en | 0x0C4E1B-0x0C4EEB | free_battle_win 1745 | 56x16 | p2 | p2:212 |
| `duel.card_battle_strip` | scrolling CardBattle strip and SNK VS CAPCOM strip of the duel board | en | 0x0BEA24-0x0BEC34 | tutorial 5505 | 168x152 | p1 | p1:138 |
| `duel.bp_panel` | BP / UP labels of the card panels | en | 0x0B23D3-0x0B2452 | tutorial 3545 | 144x24 | p2 | p2:0DC |
| `duel.ko` | K.O. | en | 0x0BECD3-0x0BEDC3 | tutorial 3765 | 40x24 | spr | spr:0EF |
| `duel.sp_popup` | big digits + SP popup | neutral | 0x0B4E1E-0x0B4F88 | bot_shop 73050 | 49x16 | spr | spr:08A |
| `duel.sp_popup_b` | big digits + SP popup (second set) | neutral | 0x0B9104-0x0B91C4 | story_duel2 27850 | 50x16 | spr | spr:08A |
| `duel.game_set` | GameSet (plane 1; plane 2 holds the glow behind it, 0x0A0250-0x0A06B0) | en | 0x0A8EAE-0x0A90BE | bot_shop 9690 | 152x16 | p1 | p1:277 |
| `duel.winner` | WINNER (vertical) | en | 0x0A0AB6-0x0A0CB6 | bot_shop 9795 | 24x104 | p1 | p1:276 |
| `duel.loser` | LOSER (vertical) | en | 0x0ABC16-0x0ABEAB | deck_save 20855 | 24x88 | p1 | p1:276 |
| `duel.get` | GET + CARD GET | en | 0x0AFAD8-0x0AFB88 | bot_shop 10010 | 48x16 | p2 | p2:1BA p2:1BB |
| `card.action_banner` | No. + ACTION (card data) | en | 0x0A2D8A-0x0A2E2A | free_battle_win 10580 | 48x24 | spr | spr:0B6 |
| `card.reaction_banner` | No. + REACTION (card data) | en | 0x0C4CED-0x0C4D9D | capcom_duel 5105 | 56x24 | spr | spr:0B7 |
| `card.action_panel` | ACTION + SP panel (hand) | en | 0x0B615D-0x0B62BC | tutorial 2655 | 72x24 | p2 | p2:0DD p2:0DE |
| `card.reaction_panel` | REACTION + SP panel (hand) | en | 0x0B69FC-0x0B6AAC | capcom_duel 5075 | 72x24 | p2 | p2:0DF p2:0E0 |
| `card.rarity_icon` | rarity letter icon | neutral | 0x0D62F9-0x0D63EF | capcom_duel 5105 | 16x16 | spr | spr:0F9 spr:0FA |
| `deck.tabs` | tab row SNK, CAP, AC, RE | en | 0x0D640D-0x0D668F | glossary_options 8815 | 160x8 | p2 | p2:0AF |
| `deck.ac_tag` | AC tag | en | 0x0BAC71-0x0BACBF | glossary_options 9015 | 24x8 | spr | spr:0CC |
| `deck.new_tag` | NEW tag | en | 0x0BAD3D-0x0BAD5D | bot_shop 32370 | 16x40 | p2 | p2:103 |
| `town.place_school` | town map place label (CF school, katakana) | ja | 0x0BDBFA-0x0BDCFA | story_duel2 1235 | 64x16 | spr | spr:14A |
| `town.place_park` | town map place label (Joyful park, katakana + kanji) | ja | 0x0BE7E2-0x0BE8E2 | story_duel2 1550 | 64x16 | spr | spr:14A |
| `town.place_duel_room` | town map place label デュエルルーム (katakana; read from the export) | ja | 0x0BDCF8, 16 tiles | ROM tile run, layout known (8 columns) | 64x16 | spr | spr:14A |
| `town.place_vs_corp` | town map place label VS.Corp. (Latin letters; read from the export) | en | 0x0BDDF6, 16 tiles | ROM tile run, layout known (8 columns) | 64x16 | spr | spr:14A |
| `town.place_gof_hideout` | town map place label G.O.F.アジト (read from a 6x view) | mixed | 0x0BDEF4, 16 tiles | ROM tile run, layout known (8 columns) | 64x16 | spr | spr:14A |
| `town.place_lab` | town map place label パワードラボ (katakana; read from a 6x view, likely) | ja | 0x0BDFF2, 16 tiles | ROM tile run, layout known (8 columns) | 64x16 | spr | spr:14A |
| `town.place_muland` | town map place label MUランド (seen by the bot, bot_trade7 3,980) | ja | 0x0BE0F0, 16 tiles | ROM tile run, layout known (8 columns) | 64x16 | spr | spr:14A |
| `town.place_church` | town map place label: katakana + 教会 (church; read from a 6x view, likely) | ja | 0x0BE1EE, 16 tiles | ROM tile run, layout known (8 columns) | 64x16 | spr | spr:14A |
| `town.place_cp_ship` | town map place label CP号 (read from a 6x view) | mixed | 0x0BE2EC, 16 tiles | ROM tile run, layout known (8 columns) | 64x16 | spr | spr:14A |
| `town.place_vanguard` | town map place label ヴァンガード (read from the export; seen by the bot, bot_opp12 173,920) | ja | 0x0BE3EA, 16 tiles | ROM tile run, layout known (8 columns) | 64x16 | spr | spr:14A |
| `town.place_lost_world` | town map place label ロストワールド (read from a 3x view, likely) | ja | 0x0BE4E8, 16 tiles | ROM tile run, layout known (8 columns) | 64x16 | spr | spr:14A |
| `town.place_joyjoy` | town map place label ジョイジョイ (read from a 3x view, likely) | ja | 0x0BE5E6, 16 tiles | ROM tile run, layout known (8 columns) | 64x16 | spr | spr:14A |
| `town.place_rooftop` | town map place label CFスクール屋上 (read from the export) | ja | 0x0BE6E4, 16 tiles | ROM tile run, layout known (8 columns) | 64x16 | spr | spr:14A |
| `town.status_bar` | town map status bar: CF2 logo, EXPAND EDITION, ALBUM (plane 1; the plane-2 cells of the same ROM blob are town map art: town.sign_*) | en | 0x0AAA12-0x0AAD81 | story_duel2 1470 | 160x64 | p1 | p1:624 p1:625 p1:62A p1:62D |
| `town.sign_shop` | town map art: yellow katakana sign (ロズワルド, read from the export) on the building at the lower left (map cells 4-7, row 20) | ja | town map tiles (bg 16 + 0x0AAA12) | town map (background 16), cells [4, 20, 4, 1] | 32x8 | p2 | p2:610+ |
| `town.sign_joyjoy` | town map art: JOY JOY sign (map cells 17-20, row 25) | en | town map tiles (bg 16 + 0x0AAA12) | town map (background 16), cells [17, 25, 4, 1] | 32x8 | p2 | p2:610+ |
| `logo.card_back` | card back SNK VS CAPCOM (object 30) | neutral | 0x0D9BA3-0x0DA2F3 | free_battle_win 1995 | 72x88 | p1,p2 | p1:206 p1:207 p1:208 p2:20C p2:20D |
| `logo.snk` | SNK logo (sprites) | neutral | 0x0ADAA9-0x0ADB69 | story_duel2 7365 | 48x16 | spr | spr:0B4 |
| `logo.snk_vs_capcom` | SNK VS CAPCOM strip (sprites) | neutral | 0x0A5722-0x0A57F2 | bot_shop 7040 | 51x32 | spr | spr:089 |
| `logo.expand_edition` | EXPAND EDITION (vertical strip) | en | 0x0B67E5-0x0B6875 | bot_shop 92165 | 8x80 | p2 | p2:1AA |
| `bg.0` | place label of story background 0 (school) | ja | bg 0 tiles 0x10FF35 | background 0, cells [0, 1, 10, 3] | 80x24 | p2 | p2:520+ |
| `bg.1` | place label of background 1 (card club) | ja | bg 1 tiles 0x10A31D | background 1, cells [0, 1, 10, 3] | 80x24 | p2 | p2:530+ |
| `bg.2` | place label of background 2 (chairman's office) | ja | bg 2 tiles 0x107624 | background 2, cells [0, 1, 10, 3] | 80x24 | p2 | p2:540+ |
| `bg.3` | place label of background 3 (school rooftop) | ja | bg 3 tiles 0x109AA9 | background 3, cells [0, 1, 12, 3] | 96x24 | p2 | p2:550+ |
| `bg.5` | place label of background 5 (park) | ja | bg 5 tiles 0x107F8A | background 5, cells [0, 1, 10, 3] | 80x24 | p2 | p2:560+ |
| `bg.6` | place label of background 6 (shop) and shop signs | mixed | bg 6 tiles 0x10E5B1 | background 6, cells [0, 0, 20, 6] | 160x48 | p2 | p2:570+ |
| `bg.7` | place label of background 7 | ja | bg 7 tiles 0x1125C2 | background 7, cells [0, 1, 10, 3] | 80x24 | p2 | p2:580+ |
| `bg.8` | place label of background 8 and the CLUB sign | mixed | bg 8 tiles 0x108C3A | background 8, cells [0, 0, 20, 5] | 160x40 | p2 | p2:590+ |
| `bg.9` | place label of background 9 (ship) | ja | bg 9 tiles 0x10B15D | background 9, cells [0, 1, 10, 3] | 80x24 | p2 | p2:5A0+ |
| `bg.10` | place label of background 10 (church) | ja | bg 10 tiles 0x10BE8D | background 10, cells [0, 1, 10, 3] | 80x24 | p2 | p2:5B0+ |
| `bg.11` | place label of background 11 and the LAND sign | mixed | bg 11 tiles 0x10F0D0 | background 11, cells [0, 0, 10, 6] | 80x48 | p2 | p2:5C0+ |
| `bg.12` | place label of background 12 (lab) | ja | bg 12 tiles 0x10CB3D | background 12, cells [0, 1, 10, 3] | 80x24 | p2 | p2:5D0+ |
| `bg.13` | place label of background 13 (hideout) | ja | bg 13 tiles 0x11327A | background 13, cells [0, 1, 10, 3] | 80x24 | p2 | p2:5E0+ |
| `bg.14` | place label of background 14 and the VS.E sign | mixed | bg 14 tiles 0x10D97D | background 14, cells [0, 0, 20, 13] | 160x104 | p2 | p2:5F0+ |
| `bg.15` | place label of background 15 (duel room) | ja | bg 15 tiles 0x110BD5 | background 15, cells [0, 1, 10, 3] | 80x24 | p2 | p2:600+ |
| `font.labels` | ROM font pieces BP, SP, UP (two glyphs each) | en | font 0x00A-0x00F | font glyphs (drawn with the text's palette) | 16x24 | font | text |
| `font.hp_sp` | ROM font glyphs HP and SP | en | font 0x1EF-0x1FF | font glyphs (drawn with the text's palette) | 8x16 | font | text |
| `font.rarity` | ROM font rarity badges S, A, B, C, D (two glyphs each) | neutral | font 0x200-0x209 | font glyphs (drawn with the text's palette) | 16x40 | font | text |
| `font.digits` | ROM font white-on-colour digits 0-9, + and - | neutral | font 0x010-0x01B | font glyphs (drawn with the text's palette) | 96x8 | font | text |
| `font.dash` | ROM font glyph 0x2D (the katakana long-vowel mark ー), which the card list rows draw themselves as the BP column's dash of action and reaction cards (ROM 0x25243E in 0x252402, 0x252B56); every colour form the text renderer gives it | ja | font 0x02D-0x02D | font glyph in every text colour form (drawn by game code, not by a string) | 96x8 | font | text |
| `rom.all_capcom` | ALL-CAPCOM | en | 0x0A0CB2, 8 tiles | ROM only (no sampled screen) | 64x8 | rom | unknown |
| `rom.updating` | UPDATING | en | 0x0AEEDE, 6 tiles | ROM only (no sampled screen) | 48x8 | rom | unknown |
| `rom.card_trade_get` | CARD TRADE GET | en | 0x0AEFD8, 10 tiles | ROM only (no sampled screen) | 80x8 | rom | unknown |
| `rom.cable_battle_death` | CABLE BATTLE DEATH | en | 0x0AF0E4, 12 tiles | ROM only (no sampled screen) | 96x8 | rom | unknown |
| `rom.deck_name` | DECK NAME | en | 0x0AF27E, 7 tiles | ROM only (no sampled screen) | 56x8 | rom | unknown |
| `rom.chara_status` | CHARA STATUS | en | 0x0AF3D8, 9 tiles | ROM only (no sampled screen) | 72x8 | rom | unknown |
| `rom.welcome` | WELCOME TO ... (with picture) | en | 0x0B62BB, 76 tiles | ROM only (no sampled screen) | 128x40 | rom | unknown |
| `rom.c_other_2d` | C-OTHER 2D | en | 0x0BB2C5, 7 tiles | ROM only (no sampled screen) | 56x8 | rom | unknown |
| `rom.draw` | DRAW + TURN CHANGE | en | 0x0BE8E0, 14 tiles | ROM only (no sampled screen) | 112x8 | rom | unknown |
| `rom.please_wait` | Please wait... | en | 0x0C07BA, 9 tiles | ROM only (no sampled screen) | 72x8 | rom | unknown |
| `rom.name` | NAME | en | 0x0C16FC, 4 tiles | ROM only (no sampled screen) | 32x8 | rom | unknown |
| `rom.c_other_3d` | C-OTHER 3D | en | 0x0C1F12, 7 tiles | ROM only (no sampled screen) | 56x8 | rom | unknown |
| `rom.win_lose` | two-kanji labels (win / lose; guess), 5 tiles each; the 4 plain line tiles after them (0x0C2F52-0x0C2F92) are not part of it | ja | 0x0C2EB2, 10 tiles | ROM only (no sampled screen) | 80x8 | rom | unknown |
| `rom.vs_small` | VS | neutral | 0x0C498D, 2 tiles | ROM only (no sampled screen) | 16x8 | rom | unknown |
| `rom.resume` | RESUME | en | 0x0C4A39, 5 tiles | ROM only (no sampled screen) | 40x8 | rom | unknown |
| `rom.card_trade_gift` | CARD TRADE GIFT | en | 0x0C4AE5, 10 tiles | ROM only (no sampled screen) | 80x8 | rom | unknown |
| `rom.cable_battle_exh` | CABLE BATTLE EXH. | en | 0x0C4BF1, 11 tiles | ROM only (no sampled screen) | 88x8 | rom | unknown |
| `rom.hi_san` | credits block (staff names) | en | 0x0C593B, 54 tiles | ROM only (no sampled screen) | 128x32 | rom | unknown |
| `rom.ryuko_etc` | RYUKO.ETC | en | 0x0C5DF1, 8 tiles | ROM only (no sampled screen) | 64x8 | rom | unknown |
| `rom.ac_re_card` | AC/RE CARD | en | 0x0C6B19, 7 tiles | ROM only (no sampled screen) | 56x8 | rom | unknown |
| `rom.ac_card_3` | AC CARD 3 | en | 0x0C6FC3, 6 tiles | ROM only (no sampled screen) | 48x8 | rom | unknown |
| `rom.all_snk` | ALL-SNK | en | 0x0C7440, 5 tiles | ROM only (no sampled screen) | 40x8 | rom | unknown |
| `rom.re_card_3` | RE CARD 3 | en | 0x0C7FF9, 6 tiles | ROM only (no sampled screen) | 48x8 | rom | unknown |
| `rom.vampire` | VAMPIRE | en | 0x0C945F, 6 tiles | ROM only (no sampled screen) | 48x8 | rom | unknown |
| `rom.mant_3` | label read as MANT 3 (unclear) | en | 0x0C96E7, 5 tiles | ROM only (no sampled screen) | 40x8 | rom | unknown |
| `rom.special_thanks` | SPECIAL THANKS credits block | en | 0x0CAE20, 64 tiles | ROM only (no sampled screen) | 128x32 | rom | unknown |
| `rom.link_battle` | link battle screen lettering (BATTLE, small English lines) | en | 0x0CE8A6, 66 tiles | ROM only (no sampled screen) | 128x40 | rom | unknown |
| `rom.continue` | CONTINUE | en | 0x0CF06D, 7 tiles | ROM only (no sampled screen) | 56x8 | rom | unknown |
| `rom.average` | AVERAGE | en | 0x0D2EBA, 6 tiles | ROM only (no sampled screen) | 48x8 | rom | unknown |
| `rom.connect` | NC CONNECT (link cable) | en | 0x0D2F66, 7 tiles | ROM only (no sampled screen) | 56x8 | rom | unknown |
| `rom.changer` | CHANGER | en | 0x0D3052, 6 tiles | ROM only (no sampled screen) | 48x8 | rom | unknown |
| `rom.justice` | JUSTICE | en | 0x0D604F, 5 tiles | ROM only (no sampled screen) | 40x8 | rom | unknown |
| `rom.all_snk_staff` | ALL SNK STAFF credits | en | 0x0D6E50, 20 tiles | ROM only (no sampled screen) | 128x16 | rom | unknown |
| `rom.result` | RESULT | en | 0x0D7A60, 5 tiles | ROM only (no sampled screen) | 40x8 | rom | unknown |
| `rom.new_game` | NEW GAME | en | 0x0D9B24, 7 tiles | ROM only (no sampled screen) | 56x8 | rom | unknown |
| `rom.chara_card` | CHARA CARD | en | 0x0DA91D, 7 tiles | ROM only (no sampled screen) | 56x8 | rom | unknown |
| `rom.sf_123` | SF 1.2.3 | en | 0x0D98D2, 5 tiles | ROM only (no sampled screen) | 40x8 | rom | unknown |
| `rom.credits_illust` | ILLUSTRATION credits block | en | 0x0A8B0A, 58 tiles | ROM only (no sampled screen) | 128x32 | rom | unknown |
| `rom.credits_capcom` | CAPCOM STAFF credits block | en | 0x0AB07C, 65 tiles | ROM only (no sampled screen) | 128x40 | rom | unknown |
| `rom.credits_director` | DIRECTOR credits block | en | 0x0BA3F2, 30 tiles | ROM only (no sampled screen) | 128x16 | rom | unknown |
| `trade.searching` | trade machine: SEARCHING | en | 0x0DAB19-0x0DAE19 | bot_trade 15845 | 88x16 | p1 | p1:235 |
| `trade.dots` | trade machine: the dots after SEARCHING | neutral | 0x0C6D15-0x0C6E55 | bot_trade 15960 | 32x8 | p1 | p1:235 |
| `trade.card` | trade machine: CARD | en | 0x0C71AF-0x0C72EF | bot_trade 15960 | 40x16 | p1 | p1:235 |
| `trade.out_put` | trade machine: OUT PUT ! | en | 0x0C81E5-0x0C83B5 | bot_trade 16070 | 72x16 | p1 | p1:235 |
| `trade.grid` | trade machine: green grid background with VS.NET (twice) | en | 0x0C87CA-0x0C8BAA | bot_trade 15765 | 160x104 | p2 | p2:1B2 |
| `trade.machine` | trade machine: the machine, small lettering on its screen | en | 0x0A7418-0x0A7988 | bot_trade 15765 | 56x72 | p1,spr | p1:400 p1:401 p1:402 p1:403 p1:405 p1:406 p1:407 spr:3F8 spr:3F9 spr:3FA spr:3FB spr:3FC spr:3FD |
| `trade.machine_label` | trade machine: label on the machine's screen | en | 0x0BE9BC-0x0BEA1C | bot_trade 15765 | 40x16 | spr | spr:286 |
| `trade.complete` | trade machine: arrows and a small English label on the machine's screen (the blob the wave-6 notes list for COMPLETE; this sample shows its first frames) | en | 0x0C4EF7-0x0C4FA7 | bot_trade 15960 | 40x16 | spr | spr:286 |
| `duel.vs_white` | large white VS of a duel introduction | neutral | 0x0B2654-0x0B2744 | bot_trade 70800 | 64x24 | p2 | p2:123 |
| `duel.vs_banner` | large VS on a red banner of a duel introduction | neutral | 0x0B7A55-0x0B7CE5 | bot_trade 70775 | 88x40 | p2 | p2:125 |

Not in the list: card pictures (425 pieces of character art; a few show logos, none was
seen with words to translate), story portraits and faces, battle effect art, and the
text the game draws with its font (that is the text worker's part, docs/l10n.md).
Strings drawn with the ROM font go through the text engine, not through this list.

### The 0x090000 objects

`docs/formats.md` decodes kind 8 (two-layer pictures). The other kinds (2, 5, 6, 7, 16,
18, 22) hold animation records, and the records name their tiles as {ptr24 to the tile
data, u16 tile count} (likely: 360 such pairs in 0x090000-0x09FFFF, and every lettering
item seen on screen starts at or inside one of them; their frame layout was not decoded).
The inventory therefore keys items by ROM tile range and takes the layout from a running
screen, which works the same for every kind.

## Override packs

A pack replaces tiles the game loads from the cartridge. Language packs and the later
upscaling phase use the same format.

### Keying

The game copies tiles from the ROM into character RAM (512 tiles of 16 bytes at VRAM
0xA000) and draws them from there. A pack names an original tile by the **FNV-1a 64 hash
of its 16 bytes** as they stand in character RAM (`cf2::gfx::tile_key`,
`tools/gfx/gfxlib.py tile_key`; both checked against a fixed value in the tests). The hash
is not ROM data, so a pack is the author's own work and can be shared.

Tiles are grouped into **items** (one inventory entry each). An item is **active** while
at least `min_tiles` of its distinct keys (default: all of them) are in character RAM.
While it is active, every character slot holding one of its replaced keys is drawn with
the replacement. This keeps a tile that also appears on unrelated screens from being
replaced there. Keys listed under `require` count for activation but are not replaced,
so an item is recognised by all of its original tiles even when only a few change.

Two optional properties of a tile change that (both are written by `tools/gfx/pack.py`
from the template; rules in `gfxlib.tile_modes`):

- **`"solo": true`**: the tile is replaced whenever it is in character RAM, active item
  or not. pack.py sets it for a tile whose 16 bytes occur only once in the ROM's graphics,
  that comes from the item's own ROM range and that shows nowhere else on the item's
  sample (and for the colour forms of a font glyph item with `"forms": "text"`). Such a
  tile can only be that lettering, so it needs no gate, and a screen that loads an item
  over several frames shows each letter replaced from the frame its tile arrives.
- **`"cells": [[plane, cell], ...]`** (position-keyed): the tile is replaced only in
  those scroll plane map cells (plane 1 or 2; cell = 32 * row + column of the 32 x 32
  VRAM map), never in its character slot, so the same tile elsewhere on screen keeps its
  picture. pack.py sets it for every tile of an item the game makes at run time (the
  highlighted buttons: they share their plain tiles with the other buttons) and for a tile
  that also shows outside the item, when the template knows each cell's map cell (items
  from a screen sample and the town map; not the story backgrounds). It is drawn while
  its item is active (or always, when it is also solo). Several items may name the same
  tile in the same cell (the highlighted buttons of one menu row); the first active one
  is drawn.

The hash-only path is unchanged: a tile with neither property behaves as before.

Palette: a tile in character RAM has no palette (the map entry or sprite chooses it), so
the native keying is by pixels only; the template records each cell's palette and
`pack.py` checks every edited pixel against it. The high-resolution path keys by tile
hash and palette (below).

### pack.json

```json
{
 "format": "cf2-gfx/1",
 "name": "My pack",
 "items": [
  {
   "id": "head.card_battle",
   "tiles": [ {"key": "8a3f...16 hex digits", "data": "32 hex digits: the new 2bpp tile"},
              {"key": "...", "data": "...", "solo": true},
              {"key": "...", "data": "...", "cells": [[1, 99], [1, 100]]} ],
   "require": [ "16 hex digits", "..." ],
   "min_tiles": 8,
   "hires": {"scale": 4, "image": "head.card_battle@4x.png"}
  }
 ]
}
```

A pack is a directory holding `pack.json` (and its high-resolution images), or the JSON
file itself. `min_tiles`, `hires`, `solo` and `cells` are optional. The loader
(`src/gfx/pack.*`) refuses a wrong format, bad hex, a key listed twice in an item,
`min_tiles` out of range, and a cell that is not [1 or 2, 0-1023].

### Language packs reference override packs

A language file (docs/l10n.md) names its packs in `"graphics"`: a path or an array of
paths, relative to the language file. `cf2 --lang FILE` and `cf2-gfx-shot --lang FILE`
load them. `cf2 --gfx PACK` (repeatable) loads packs without a language.

```json
{"format": "cf2-l10n/1", "language": "xx", "name": "...", "graphics": "graphics/xx", "strings": {...}}
```

### Limits of native-size replacement

- A hash-keyed tile is replaced wherever it is shown while its item is active. Tiles used
  several times (the plain body of a button, the white inside of a bubble, a sky tile in a
  background) change in one place only when they are position-keyed (scroll planes only;
  a sprite tile has no stable position). The exporter marks them: **locked** (one colour
  all over, or not part of the item: never changed) and **shared** (also shown outside the
  item on that screen: allowed, with a warning; position-keyed when its map cells are
  known). Lettering itself is almost always made of tiles of its own.
- A one-colour tile (all white, all transparent) cannot carry new ink: new letters must
  fit into the item's own tiles.
- Some tiles are made at run time: the highlighted menu buttons are not in the ROM
  (`btn.*_lit`). They are keyed from a sample of that state, by position.
- Four colours per tile, from the tile's palette.
- `font.dash` (ROM glyph 0x2D, ー) is a font glyph the card lists draw themselves as the
  "no BP" dash (ROM 0x252402, 0x252B38; docs/notes-gfx.md). Its 12 colour forms are solo,
  so a pack's picture replaces the dash wherever it is drawn. With a language pack all
  translated text uses the pack's fonts, so only these game-built strings show the glyph;
  a graphics-only pack (`cf2 --gfx`) that includes the item would also change ー in the
  Japanese text. Put it in a language's packs only.

## K2GE hook

The only change to the machine (`src/ngpc/k2ge.h`, `src/ngpc/k2ge.cpp`; 19 lines added, 2 changed, mostly the comment;
then 9 added and 2 changed on 2026-11-23 for position-keyed tiles):

- `struct RenderHook { virtual void before_line(int line, const K2GE &); const uint8_t *chars;
  const uint8_t *const *cell_chars[2]; }` and `K2GE::render_hook` (default nullptr).
- `render_line()` calls `render_hook->before_line(line, *this)` before drawing each
  visible line; `tile_row()` reads character data from `render_hook->chars` when it is set,
  else from VRAM.
- `draw_plane()`: while `cell_chars[p]` is set (p 0 = plane 1, 1 = plane 2), a map cell
  whose `cell_chars[p][32 * row + column]` is not null is drawn from those 16 bytes
  (flips and palette still from the map entry) instead of its character slot.

The CPU still reads and writes VRAM, so the game cannot see a pack: RAM, VRAM, timing and
saves are the same with or without one. `cf2::gfx::TileOverrides` (`src/gfx/override.*`)
is the native-size hook: before each line it compares character RAM with the copy it saw
last (one 8 KiB compare when nothing changed), rehashes changed tiles, updates which items
are active, and points `chars` at its shadow copy (or at nothing when no slot is
replaced). When character RAM or the map (VRAM 0x9000-0x9FFF, one 4 KiB compare) changed
and the pack has position-keyed tiles, it points each plane cell that shows such a tile
of an active (or solo) item at the replacement (`cell_chars`). A tile the game rewrites in
the middle of a frame shows from the next line on.

**High-resolution renderer (Phase 7), not built.** It would subclass `RenderHook`, keep
`chars` unset, and in `before_line` record the per-line state the game changes during a
frame (scroll registers 0x8032-0x8035, window 0x8002-0x8005, sprite table, palettes).
After line 151 it draws the frame itself at N times the size: for every map cell and
sprite it takes the tile and the palette, looks up the tile hash plus palette colours in
the high-resolution items (`PackItem::hires_image`, `hires_scale`; `TileOverrides::slot_source`
tells which item and tile a slot belongs to), and draws either the large art or the
scaled-up native tile. The emulated machine does not change for that either.

## Tools

| Tool | Does |
|---|---|
| `tools/gfx/scan_all.sh [ROM]` | runs `cf2-gfx-scan --scan` over the `tests/inputs` scripts: a screen sample (PNG + RAM/VRAM) whenever the graphics change, into `work/gfx/scan/` (3,567 samples on 2026-11-22) |
| `tools/gfx/survey.py` | finds the ROM source of every visible cell of every sample, merges the ROM ranges, writes `work/gfx/survey/ranges.json` and labelled contact sheets |
| `tools/gfx/town_map.py [--scan DIR...]` | the town map (background 16): which ROM blob fills the character slots its map entries past its own 281 tiles name, on every town map sample; renders the whole 40 x 32 map as the ROM's entries draw it and as the samples show it (`work/gfx/town/map*_x3.png`) |
| `tools/gfx/unseen_blobs.py` | the tile blobs the object records name that no sample showed, as tile strips (`work/gfx/survey/unseen_NN.png`) |
| `tools/gfx/export_text_graphics.py [--only IDS]` | each inventory item as `work/gfx/export/<id>/<layer>.png` (native size; magenta = colour 0, transparent), a 4x preview with the cell grid (green editable, orange shared, red locked) and `template.json` |
| `tools/gfx/pack.py --out DIR ITEMDIR...` | builds `pack.json` from edited item PNGs; checks size, that every pixel is one of its cell's 4 colours, locked cells, and consistent edits of a tile used twice; copies `<layer>@Nx.png` as high-resolution art |
| `tools/gfx/make_test_pack.py` | the synthetic test pack (below) |
| `tools/gfx/compare.py OUT DIR...` | side-by-side frames of several runs |
| `tools/gfx/inventory_md.py` | the inventory table above |
| `cf2-gfx-scan` | interpreter run: `--png-at`, `--png-every`, `--dump-at`, `--scan`, `--gfx PACK`; prints when each pack item was shown |
| `cf2-gfx-shot` | the same on the recompiled game, plus `--lang FILE` and `--game LIST` (needs `CF2_ROM`) |

### Making an override pack

```
cmake --build work/build-gfx --target cf2-gfx-scan
tools/gfx/scan_all.sh                       # screen samples (a few minutes)
tools/gfx/export_text_graphics.py           # work/gfx/export/<id>/
# edit work/gfx/export/<id>/<layer>.png in any paint program: keep the size and use
# only the colours already in each 8x8 cell (see the .x4.png grid); optionally add
# <layer>@4x.png at 4 times the size
tools/gfx/pack.py --out work/mypack work/gfx/export/head.card_battle work/gfx/export/duel.loser
work/build-gfx/cf2-gfx-scan --rom ROM --input tests/inputs/story_duel.txt --gfx work/mypack \
    --png-at 6000 --out work/gfx/shots/mine
```

## Test pack

`tools/gfx/make_test_pack.py` draws our own 3x5-pixel lettering on a striped plate over
seven items: `title.press_a`, `head.card_battle`, `head.main_menu`, `btn.story`,
`btn.story_lit`, `duel.loser` and `bg.1`. It only paints cells that are the item's own
(not shared, not repeated), so the plates show where native replacement can and cannot
reach. Screenshots (viewed): `work/gfx/shots/final_1.png` and `final_2.png` (left without
the pack, right with it; `deck_save` frames 60, 1000, 6000, 20870, 47300, 47400) and
`work/gfx/shots/sheet_lang.png` (the recompiled game with `work/gfx/test-lang.json`, a
language file with the sample English strings and `"graphics": "testpack"`).

## Name entry

### The ROM screen

The screen (`story_duel` frame 700: heading NAME, the name so far, the grid, the line
"katakana / ABC / end", a prompt in the dialogue box) is a general text entry: the same
code enters deck names. Facts (disassembly, `docs/notes-gfx.md`):

- Three pages: hiragana, katakana, ABC (capitals, digits, punctuation). Page p's grid is
  the string at the pointer at 0x2479F8 + 4p: rows of 17 cells separated by 0B, four rows
  shown at a time; further four-row blocks follow (pointers at 0x247A08-0x247A43).
  draw_text draws a page at 0x247979 (capacity 68, rows of 17).
- Selecting a cell (0x2508AB): cell index B, byte offset B + B/17 into the page string;
  the byte is stored into the buffer at RAM 0x6516 at the cursor position, the page and
  cell are remembered per position (0x6C/0x76 in the task record), and the buffer is
  redrawn (draw_text, capacity 10). Two cells (offsets 0x45, 0x46: the voicing marks) do
  not add a character: they replace the previous one by the same cell of the voiced /
  semi-voiced table (0x247A08 / 0x247A18); a 40 there means "has no such form".
- B deletes the last character (0x25098F). The maximum length comes from the table at
  0x2477D1 by entry mode: 5, 10, 4, 5. The player's name (mode 0) is copied from 0x6516
  to RAM 0x42C0, 5 bytes plus a 0x00 at 0x42C5 (0x2477D9); 0x42C7 holds another value.

### Design for language packs (`src/game/name_entry.*`)

A language file gets a `"name_entry"` object:

```json
"name_entry": {
 "compose": "none",
 "pages": [
  {"label": "ABC", "rows": ["ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ \u2423-.!?"]},
  {"label": "abc", "rows": ["abcdefghij", "klmnopqrst", "uvwxyz"]}
 ]
}
```

Each code point of a row is a cell, a space is an empty cell, U+2423 enters a space.
`"compose": "hangul"` lets cells be compatibility jamo (U+3131-U+3163) that compose into
syllables with the two-set keyboard rules (a final consonant moves on when a vowel
follows; double finals and double vowels combine; delete takes back one jamo).

**How a name is stored.** The game's own fields and sizes are kept, so the save layout
does not change:

| Character | Stored as | Without the pack |
|---|---|---|
| A-Z, 0-9, space, `! % & ' ( ) + , - . / : ?` | the ROM font byte (0x41-0x5A, 0x30-0x39, 0x40, ...), the same bytes the ROM's ABC page enters | shows the same |
| another character of the alphabet (lowercase, accents, Cyrillic, jamo) | one byte from the pack range 0x60-0xFF, in grid order (up to 160; with Hangul from 0xA6, up to 90) | a kana glyph |
| a Hangul syllable s (0-11171) | two bytes 0x60 + s/160, 0x60 + s%160 (lead 0x60-0xA5) | two kana glyphs |

Every stored byte is a ROM glyph code 0x20-0xFF, never 0x00 or a control code, so a save
made with a pack loads and plays without it; the name just shows as kana. The 5-byte
player name holds 5 Latin characters or 2 Hangul syllables (plus a jamo or Latin
character); deck names (10 bytes) hold 5 syllables.

### Status

Done and tested (ROM-free, `name_entry_latin`, `name_entry_hangul`): the alphabet reader,
the storage scheme (encode/decode), the editor (type, delete, length limit) and Hangul
composition.

Not done (bounded): the screen itself still runs the ROM routines. Replacing it needs (1)
readable routines for the page drawing (0x247979), cell selection (0x2508AB) and
delete (0x25098F) that use `name_entry::Alphabet` / `Editor`, installed through
`src/game/routines.cpp` (not owned by this worker), with the cursor movement adapted to
the pack's row lengths; (2) the text renderer drawing a stored name's pack codes as the
pack's characters (`Alphabet::decode` is the API for that), in the player-name insert
`{name:player}` and the name drawer 0x206589 (text worker's files). Until then a
language pack can only offer the ROM's own pages, whose ABC page already gives Latin
capitals and digits.
