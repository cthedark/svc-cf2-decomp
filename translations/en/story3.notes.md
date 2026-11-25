# story3.json notes (story part 3: text.4297-5011, kind story)

Covers every `story` key in text.4297-5011 whose Japanese is not empty: 252 keys (the other
106 in the range are empty in the ROM and are left out). The two `story_menu` keys in the range
(5001, 5006) are in `core.json` and not repeated here. Chapter content: Zett joins the Card Club,
the CP party and the demo battle with Cap, Neo Mantle / Robo Mantle stealing the cards, Kei's
visit, Comet at Rooster Church, the Robo Mantle army at VS. Entertainment, Game Mantle Lady vs.
Robo Mantle ZERO, the final battle with Sis, and the ending epilogue (4700-4836).

Built by `work/l10n/en/work/build_story3.py` from `work/l10n/en/work/story3_en.py` (pages
separated by a pilcrow; the builder word-wraps each row to 18 tiles with the pack's font, pads each
page to 3 rows so page breaks fall where the Japanese has them, and copies the source's leading
`{speaker:N}`). Edit the .py and rerun the builder from anywhere. Source dump for reading:
`work/l10n/en/work/story3_src.txt` (`story3_dump.py`).

`check.py work/l10n/en/story3.json`: 252 translated, 0 errors, 0 warnings, ASCII only.
A test merge with `core.json` (`merge_packs.py`) gives 0 warnings and 0 errors.

## Decisions

- 遊び (what VS. Entertainment sells and what Sis wants to erase) is **"fun"** throughout
  (4461, 4463, 4592-4597, 4611, 4700): "erase every last bit of fun from this world", "I'll remind
  you how great fun is!". "Play" read badly in English.
- Robo Mantle's ロボ tic is **"Beep!"**, as the glossary says, including while disguised as Neo
  Mantle (speaker 31). The joke at 4552-4554 then reads "All that beep-beeping is proof enough!" /
  "...'Beep'? ...he did keep saying that...". 4509-4511 (ロボ! / ロボロボ! / ロボボボボ!) are
  "Beep!" / "Beep beep!" / "Beep-eep-eep-eep!".
- ゲーマントレディ in dialogue is **"Game Mantle Lady"** (the label text.3019 is "G. Lady"). At
  4577 she says "Show your teacher what you can do", keeping the slip that gives away that she is
  Rip.
- Speaking names: キャップ・コム = **"Cap Com"** (4390) and シス・テム = **"Sis Tem"** (4592) keep
  the Capcom / "system" puns. ゼット・C・デトロイト = **"Zett C. Detroit"** (4333).
- Comet becoming a シスター (4730) is "a Sister", which also echoes Sis's name.
- Proverbs: 将を射んと欲すれば先ず馬を射よ (4454) = "To shoot the general, first shoot his horse";
  備えあれば憂いなし (4474) = "Better safe than sorry"; ヒの中ミズの中 (4468) = "through fire and
  water"; かくかくしかじか (4357) = "Blah blah, yadda yadda...".
- 4483 「オレのあついコスモで」 is a Saint Seiya reference: "my burning Cosmo". Haruna's follow-up
  (4493) is "you're turning into a certain someone".
- 4380 「{text:id}」他、10枚: the insert gets its own row with no quotes ("Today's ten new cards
  include / {text:id} / and more..."), per the glossary's insert rule.
- 4505-4507: 256 robots, "256 is a nice round number... the basics of basics" kept (binary joke).
- 4503 is spoken by speaker 0 (the player) in the ROM but is just ロボ!; translated "Beep!" as is.
  Probably a robot line with the wrong speaker in the original.
- Voices: Kei in light dialect ("ya", "ta", "'n'", "ain't"); Torao with CAPS; Dogo "eh~!"; Fuwa
  "thou/thee, this humble ninja"; Nanako "Me ... wassa!"; Zett "honey"; Haruna "~" endings and
  talks about herself as "Haruna".
- Band names at the CP party (4370) are romanised parody names: "Mono Crow", "I'm Not Boy",
  "El Dorado".

## Duplicates with other parts

5000-5005 are the clubroom practice lines, near copies of text.5040-5044 in story part 4:
5002 "Then~... Let's! Card! Battle~!", 5003 "Is that so~? Then, shall we go somewhere else~!",
5004 "Ehehe~! Haruna wins~! Yaaay!", 5005 "Haruna loses~! Then, as a reward, Haruna will give you
this card~!". Align them with story4's wording when merging if they differ.

## Unsure

- 4301 あのクソオヤジ! "That stupid old geezer!": probably the guard who threw Riku out.
- 4322 (ガラガラガラ…) is the sliding door: "(Rattle rattle rattle... slam.)".
- 4439 "Good point... Thanks, Kei!" answers Kei's advice (4449); the script order does not show
  which line comes just before it.
- 4742 アソウさんの気ぐろう (気苦労) = Aso's worrying about the other two: "get a break from
  worrying about them".

## Proposed (glossary additions)

| Japanese | English | Note |
|---|---|---|
| ルースター教会 | Rooster Church | Comet's church (4450, 4730) |
| 激突三人組 | the Clash Trio | Torao, Dogo and Aso (4740); align if an earlier part named them |
| ゲーマントレディ | Game Mantle Lady | full name of G. Lady in dialogue |
| ロボマントZERO / 12号 | Robo Mantle ZERO / Robo Mantle No. 12 | |
| キャップ・コム / シス・テム | Cap Com / Sis Tem | full names, puns |
| ゼット・C・デトロイト | Zett C. Detroit | |
| VS.NET / DCせつぞく | VS.NET / DC Link | text.677 already uses "DC link" in system text |
| 遊び (as a theme) | fun | |
