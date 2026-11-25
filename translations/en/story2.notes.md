# story2.json notes (text.3944-4296, kind story)

237 strings: every key in the range whose Japanese is not empty (116 are empty in `ja.json`
and stay out). Story arc: Club Vanguard (Shin, Kei) -> Joyful Park (Neo Mantle, first sight
of Robo Mantle) -> the love letter and Yashichi -> Comet -> MV Land and Nanako's ray gun ->
the C.O.F hideout -> Powered Lab (Nanako, who points at Cap).

Built by `work/l10n/en/work/story2/build.py` from `story2_en.py` (one list of pages per
entry). The builder pads every page but the last to 3 dialogue rows, wrapped at 18 tiles in
CF2 Mono 8 with `{name:player}` counted as 3 tiles (5 letters), so page breaks land where the
Japanese has them. No page needs more than 3 rows. The file has no `fonts` field, so it does
not override core.json's when merged.

Checks: `tools/l10n/check.py work/l10n/en/story2.json`: 0 errors, 0 warnings. Merged with
core.json by `merge_packs.py` (to /tmp): 0 errors. ASCII only, no Japanese left.

## Decisions

- Forms of address: Haruna's さん is kept as "Mr. Neo Mantle", "Miss Kei", "Mr. Shin",
  "Mr. Fuwa" (she is the polite one, and "Mr. Robo Mantle" is part of the joke). Riku drops
  さん. Neo Mantle's くん is "Mr. {name:player}" / "Miss Haruna". Fuwa's どの is
  "Sir {name:player}" / "Lady Haruna". Every one of these keeps an even number of characters
  before the insert.
- Yashichi also says センパイ (a first-year speaking to Riku) in text.4069. The glossary
  reserves "Senpai" for Haruna. I kept "Senpai" there because it is the natural word for a
  first-year speaking to an older student. Change it to "you" if Senpai must stay Haruna's.
- Neo Mantle's laughs are rendered as "Fwahahaha!" at about the source length.
  Robo Mantle's ロボ is "Beep!" (glossary).
- Nanako: "Me" for ミー, "wassa" for わさ/のよさ; "Me's" only once (4196). ゲンシぶんかいガン =
  "Atomizer Gun" (used again by Haruna in 4235). ノーズイピリピリビーム = "Brain-Tingle Beam".
  ロボマントZERO = "Robo Mantle ZERO".
- C.O.F: 「カード・オブ・ファイターズ」 = "Card of Fighters" (the odd word order is the joke,
  so it stays). 「B.O.Fのやかた」 = "B.O.F Manor" (only named in passing).
- 「カードファイターズ」 (the product VS. Entertainment sells, 4293) = "Card Fighters".
- Comet's proverbs: 義を見てせざるは勇なきなり = "To see what is right and not do it is a lack
  of courage"; 知識は力なり = "Knowledge is power"; 少年よ大志を抱け = "Boys, be ambitious";
  壁に耳あり障子に目あり + 電話に盗聴器 = "Walls have ears, doors have eyes, and phones have
  bugs to boot".
- Riku's repeated "…はぁ…" to Comet = "...Uh-huh...". ズコッ! = "(Faceplant!)".
- Narration parodies RPG messages: 4074 "{name:player} started going out with Yashichi!",
  4128 "{name:player} and Yashichi broke up!".

## Puns and jokes

- 4246: 水も滴るいい男 (lit. "a fine man, dripping with water", meaning very handsome). Shin
  is soaking wet and is giving himself away. Rendered as "A guy looks best when he's dripping
  wet!". The slip still reads; the idiom itself does not exist in English.
- 4121: スパッと参上!スパッと解決! = "Here in a flash, solved in a flash!" (a sound-word
  catchphrase).
- 4104: Fuwa writes ねおまんと in hiragana (an unfamiliar foreign word for him). Rendered as
  "neo mantle" in lowercase quotes.

## Unsure

- 4245 follows a gap (4240-4244 are empty), so I could not see which line made Haruna ask
  how Shin knows Neo Mantle is handsome. It is probably 4252 ("that handsome Neo Mantle"),
  shown before it in the game. The English works either way.
- 4084 / 4085 and 4159 / 4160 are the lose / win variants after the Yashichi and Comet
  duels. I read 4084 and 4160 as the player losing ("letting me win", "not bad at all").

## Proposed glossary entries

- ゲンシぶんかいガン: Atomizer Gun
- ノーズイピリピリビーム: Brain-Tingle Beam
- ロボマントZERO: Robo Mantle ZERO
- カード・オブ・ファイターズ: Card of Fighters (the expansion of C.O.F)
- B.O.Fのやかた: B.O.F Manor
- カードファイターズ (the product in the story): Card Fighters
