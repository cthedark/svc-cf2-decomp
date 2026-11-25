# profiles.json notes (card profiles, text.2500-2924)

424 strings: every `card_profile` key with Japanese (text.2500 is empty in the ROM and is left
out). Source: `work/l10n/ja.json` only. Generated from `work/profiles_en.txt` (one card per
line, `N|row1|row2|row3`) by `work/build_profiles.py`; edit the .txt and rerun from the repo
root. `check.py` on profiles.json alone and merged with core.json: 0 errors, 0 new warnings.

## Layout

- Every profile keeps the Japanese shape: 3 rows of at most 36 characters (18 tiles, 2 Latin
  letters per tile), with explicit `{br}`s so word wrap never decides the breaks.
- Character cards (1-320): rows 1-2 are the blurb, row 3 the series label. AC/RE cards
  (321-424): row 1 is the cast label, rows 2-3 the text, as in the Japanese.
- 〈...〉 is written `<...>` (ASCII; the pack font has no 〈〉). 「」 become `"..."`; a
  quote continued on the next row starts with one space, as the Japanese indents with 　.
- `<Art: TONKO>` etc. for the イラスト: illustrator cards, names as given.
- Dropped the ROM's ligature glyphs in running text: `M{g:r.}` -> "Mr.", `N{g:o.}` ->
  "number", `{g:0x1E6}` (long dash) -> "-" or a spelled-out vowel (T-Rex, Kyo-1, "Aura
  Spaaark"). No structural tags occur in this kind.
- 386 (Repeat a Year) ends with a stray `{br}` in Japanese (an empty 4th row); dropped.
  53, 171, 204, 234 have an empty middle row in Japanese; 53 is filled, the others stay empty.
  417 has a doubled 」」 typo in Japanese; not copied.

## Names and series

- Card and series names follow glossary.md (Western Capcom names: M. Bison, Vega, Balrog,
  Akuma, Charlie, Hsien-Ko/Mei-Ling, Jon Talbain, Rikuo, Huitzil, B.B. Hood, Kenji, Tessa,
  Ginzu, Mack the Knife, Baby Head, Nemesis, Servbots, Volnutt).
- In-text references to other characters use the same names: さいしゅう = Saisyu, ロック
  (Legends) = Volnutt, フーバーはかせ = Dr. Hoover, ゴウキ joke "His name is Akuma".
- Series row for ふううん: glossary's "Savage Reign / Kizuna Encounter series" is 38+2
  characters, too long for 36; written `<Savage Reign/Kizuna Encounter>` (31).
- ディノクライシスシリーズ: written "Dino Crisis series" (the Japanese says シリーズ; the
  glossary table lists just "Dino Crisis").
- にじいろちょうのキセキ: `<Quiz Nanairo Dreams>` (glossary's "Saki's game (...)" is a
  description, not a label).

## Voices and jokes kept

Terry's "OK!!", Joe and Dan's bragging, Akari and Tsugumi's Kansai warmth ("ya hear",
"'kay", "hon"), Choi's lackey tic, Karin's lofty "you see", Rolento's speech-making,
Anakaris's echo (ささげよ -> げよげよ...: "unto me... me me me me"), Q-Bee's katakana hive
speech in CAPS, Lord Raptor's "dead and lively" (ゲンキにシんでる), Sodom's mangled English
with a "Translation:" line, Dhalsim's repeated "Yoga master", Fur's "nya", Neo Poke's "nyo",
Mint's baby talk "Gimme dat?", the Hoehoe "(Translation: ...)" gag, Kuroko's secrecy.

Puns not kept: 321 ファイト100倍 (an Anpanman catchphrase) is just "Fight power times
100!"; 348 招き猫 keeps the beckoning idea ("Don't beckon weird stuff!"); 104 (ウソ)
became "(Not!)".

## Unsure (no official English known to me; romanised or guessed)

- Cast labels of cameo characters not in the card list: White (324), Marie Miyabi (327),
  Koryu (334), Ripper & Hopper (335), Sally (342), Ran & Megumi (347), Pure & Fur (348),
  Zieger (358), Rinz (362), Lily (367), Momo (368), Nagare (374), Tsukushi (379), Hyakutaro
  (381), Kotetsu (382), Sho Kirishima (389), Neo Poke & Kaibito (396), Manari (408), Yusa
  (409), Flare (411), Cecil (416), Lou & Shiba (417), Wan & Hoehoe (418), Tonpu/Peipu/Shipu
  (419), Tiara (420), Marky & Mel (422).
- 394 サウスジェイフンたい: "South Jae Hoon Squad" (a cheer squad?).
- 410 かいていユガ: read as 海底 "Seabed Yuga".
- 238 アイスラーン: "Islaan" (Tessa's homeland).
- 236 グリーディア: "Gleedia".
- 203 ちょうこうは: read as 超硬派, "ultra-tough".
- 97 しきょう (死狂): rendered loosely as "a killer, ruined by bloodlust".
- 241 Batsu's きあいだん kept as "Kiai-dan".
- 25 ラ・モール: "L'Amor" (King's bar).

## Proposed (for the glossary)

- Short series label for ふううん in 36-character rows: "Savage Reign/Kizuna Encounter".
- `<...>` as the ASCII form of 〈...〉 in profiles.
