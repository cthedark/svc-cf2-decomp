# story4.json notes (text.5012-6249, kind story)

254 keys: every `story` key in the range whose Japanese is not empty. The 39 `story_menu`
keys in the range are in `core.json` and are not repeated here; the empty `story` keys are
left out. `check.py work/l10n/en/story4.json`: 0 errors, 0 warnings. `merge_packs.py` with
`core.json` first: 0 overrides, merged check 0 errors.

Built from `work/l10n/en/work/story4_en.py` by `work/l10n/en/work/story4_build.py` (edit the
.py, rerun from the repo root). The source is written page by page; the builder lays out
each line with `cf2text.fit` (CF2 Mono 8, inserts at 8 tiles), refuses a page over 3 rows and
pads with `{br}` so each page starts at the top of the box, the way the Japanese places its
page breaks. No line wraps, so the rows are exact except for lines with `{name:player}`.
Those lines are short enough that an 8-tile name still fits on one row. `story4_rows.py`
prints the row count of each line.

Scenes: Haruna/Zett in the Card Club (practice, Support Hints, the 100% Support reward
with the trade machine recipes), Rip and G. Lady (Free Battle unlock), Torao's gang, Fuwa
and Yashichi, Kido's Bargain Sale, Fou, Shin/Kei at Club Vanguard, Cap and Comet, Nanako's
Dowsing Machine, the collapsed ceiling with Neo Mantle, and Robo Mantle getting lost.

Decisions:
- Lines without a `{speaker}` tag (5041, 5051, 5091, 5112, 5302, 5371, 5732, 6232, ...)
  continue the menu before them, so they keep that speaker's voice.
- The hero is "Riku" only through `{name:player}`. Other characters' honorifics are dropped
  ("Kido", "Comet", "Fuwa", "Cap"), except "Ms. Rip" and Neo Mantle's "{name:player}, my
  boy!".
- Card references in 5081/5094 are character names in quotes: "Tsukushi", "Geese" and
  "M. Bison" (ベガ = M. Bison per the glossary), "Grand Master". The cards themselves are
  probably Reset Button (379), World Conquest (384) and Genesis (424), based on the
  profiles text.2879/2884/2924. The dialogue never names them.
- スト2の「さくら」 became "Street Fighter's "Sakura"". The Japanese says Street Fighter II,
  but Sakura is not in II, and the series name is safe.
- 5401/5501 keep `{choice2}` with the two choice lines "Duel" / "Shop" and "Duel" /
  "Trade Machine".
- しゅぱぱぱ (Yashichi throwing shuriken) = "(Swish-swish-swish-swish!)"; ゴチソウサマ (Aso, at
  the lovebirds) = "...Get a room..."; もってけドロボー = "Take it, ya thief!".
- ネオマント laugh ふははは... = "Fwahahahahahahahahaha!" (also for ????? 6023, who is
  Neo Mantle, and Robo Mantle). おほほほ = "Ohohohohohohohohoho!".
- 5193 イキがつづく ("how do they keep their breath") refers to the long laughs: "How do
  they laugh that long without breathing".
- Robo Mantle's ロボ = "Beep" at the end of a sentence, not on every clause. ロボボボボ =
  "Beep-beep-beep-beep-beep...".
- 5795/5796 `C078　タバサ` looks like a leftover label (card C078 = Tessa): "C078 Tessa".
- 5740: the Japanese has a typo (できれは for できれば); translated as intended.

Puns or flavour not kept:
- ス・テ・キ (Yashichi, 5372) spelled out syllable by syllable: "so dreeeamy!".
- ぱわぁあっぷ (Fuwa's hiragana "power up", 5302): "POWERED UP" in quotes.
- ダウダウダウジングマッスィ～ン: "Dow-Dow-Dowsing Machiiine".
- 天よぶ、地よぶ、人がよぶ (a stock hero entrance line): "Heaven calls! Earth calls! The
  people call!".

Unsure:
- 5122 アナタをころして、私もしぬわ～ is a stock jealous-lover gag line; rendered "I'll end
  you, and then myself~!". Soften it if that is too dark for the pack.
- 5030 ハルナ達のおしろ ("Haruna and co.'s castle") read as the Card Club room.
- 5100 ラッソくん = Rip's pet squirrel, romanised "Lasso".
- 5722 ホショウ手続き = "filing the claims" (compensation paperwork for stolen cards).

Proposed (not in the glossary):
- ゲーマントレディ (G. Lady's full name in dialogue, 5171-5193) = **G-Mantle Lady**. The
  speaker label stays "G. Lady". Other story parts that use the name should spell it the
  same way.
- ラッソ = **Lasso** (Rip's squirrel).
- ダウジングマシーン = **Dowsing Machine**; VS.NET kept as is.
- バーゲンセール = **Bargain Sale** (Kido's sale, capitalised as an event name).
- 無線ユニット (written with kanji here) = "wireless unit", the same as むせんユニット.
