# story4.json notes (Korean, text.5012-6249, kind story)

254 keys: every `story` key in the range whose Japanese is not empty (the 39 `story_menu` keys
in the range are in `core.json` and are not repeated; empty `story` keys are left out).
Translated from `work/l10n/ja.json`; `work/l10n/en/story4.json` was read only for context.

- `python3 tools/l10n/check.py work/l10n/ko/story4.json`: 0 errors, 0 warnings, no missing
  glyphs.
- `merge_packs.py /tmp/ko_s4_merge.json work/l10n/ko/core.json work/l10n/ko/story4.json`:
  0 overrides; merged check 0 errors, 2 warnings (text.896/898, the known core.json ones).

Built from `work/l10n/ko/work/story4_ko.py` by `work/l10n/ko/work/story4_build.py` (a copy of
the English builder: pages separated by a blank line, each page fitted with `cf2text.fit` in
CF2 Mono 8 at 18 tiles, inserts counted as 8 tiles, at most 3 rows per page, padded with `{br}`
so each page starts at the top of the box like the Japanese). Run from the repo root:
`python3 work/l10n/ko/work/story4_build.py`. `story4_rows.py` (run in that folder) prints
lines that word-wrap: it prints nothing, so no line wraps and every row is exactly as written.
Page breaks follow the Japanese page by page. `story4_src.txt` (from `story4_dump.py`) is the
Japanese with the Korean story menus for context.

Not checked on screen: none of the input scripts reach these scenes (late story: Kido's sale,
Club Vanguard, VS. Entertainment, the collapsed ceiling, Robo Mantle lost). Layout was checked
only with the game's own wrap rule in `cf2text.py`.

## Decisions

- Voices per glossary: Haruna `~요~`, Zett short 반말 (self 나, お前 = 너), Rip cheerful 반말
  with her questioning `?` endings kept ("시작한다?", "줄게?") and self 선생님, the hero
  존댓말 to Rip and 반말 to Kido/Cap/Neo Mantle, Torao rough 반말, Aso lazy, Dogo `~습죠`, Fuwa
  하오체 + 소인, Yashichi 해요체, Kido loud 반말, Fou `~해!` (once per line), Shin 이 몸, Kei light
  경상도 (`~나?`, `~데이`, `뭐꼬`, `그라믄`, `~고?`), Cap 하게체 + 자네, Comet `~답니다` (兄 =
  오라버니), Neo Mantle theatrical 하게체 + `{name:player} 군`, Nanako `~와사` (ミー = 나,
  ユー = 너), Robo Mantle `~로보`.
- G. Lady (speaker 19, Rip in disguise) speaks a haughty ladylike 해요체 (`~랍니다`, `~예요`)
  to set her apart from Rip's 반말.
- Inserts: `{name:player}` is only followed by `군`, `씨`, a comma or `!`; no particle after an
  insert anywhere.
- Laughs built in code to fit one row: ふはは... = 후 + 하x16 + `!` (17 tiles + `!`); with a
  trailing `…` 후 + 하x15 + `...` (6211, 6220). おほほ... = 오 + 호x16. ぬぁはは... (Torao) =
  으 + 하x15. しゅぱぱぱ... = `(슈파파파파파파팟!)`.
- 5081/5094 card hints: つくし = "츠쿠시", ギース = "기스", ベガ = "베가", グランドマスター =
  "그랜드 마스터", ストライダーひりゅう = 스트라이더 비룡, レアリティC/D = 레어도C/D, 2しゅるい = 2종류.
  スト2 became **스파** (the usual Korean fan shorthand for Street Fighter): Sakura is not in
  Street Fighter II, and the English pack made the same fix.
- 5401/5501 kept as RAW with `{choice2}`: 대전한다 / 숍 and 대전한다 / 트레이드머신.
- 5795/5796 `C078　タバサ` (a leftover label, card 238 = 타바사): `C078 타바사`.
- 5740: the Japanese typo できれは (= できれば) translated as intended.
- 6024 見参 = 등장 (견참 is not used in Korean); 5181 参上 = 참상.
- 6032 大船に乗った気でいたまえ = "마음 푹 놓고 있게!".
- 5264 ゴチソウサマ (Aso at the lovebirds) = "...염장 지르네...".
- 5484 ものはためしだ = "밑져야 본전이다!".
- 6235 (泣) = `(엉엉)`.

## Puns or flavour not kept

- ス・テ・キ (5372): "멋.져.요!" (spelled out with periods; ・ is not used).
- ぱわぁあっぷ (5302): "파워~업" in quotes.
- ダウダウダウジングマッスィ～ン (5983/5984): "다우다우다우징 머쉬~인"; short form 다우징 머신.
- Torao's katakana-sprinkled speech (ダ, ゼ, ヨ in katakana) has no Korean equivalent; plain
  rough speech.
- Fou's 来来 (5500/5520): "어서 오라 해!!" (no Chinese reading).

## Unsure

- 5122 アナタをころして、私もしぬわ～ (Yashichi's stock jealous-lover gag): "당신을 죽이고, 나도
  죽겠어요~!". Soften it if that is too dark.
- 5131 はぐれちゃって = "잠깐 놓쳐 버려서요" (lost track of Haruna).
- 5722 ホショウ手続き = "보상 절차" (compensation paperwork for the stolen cards).
- 5830 ヒトスジナワではいかない強さ = "만만치 않은 실력자" (paraphrase).
- 6111 Zett calling Haruna ハニー: kept as "허니!".

## Proposed (not in the glossary)

- ゲーマントレディ (G. Lady's full name in dialogue, 5171-5193) = **G망토 레이디** (G as in the
  speaker label G.레이디, マント = 망토 like 네오망토). Other parts should spell it the same.
- ラッソ (Rip's squirrel, 5100) = **라쏘** (Rip says 라쏘 군).
- ダウジングマシーン = **다우징 머신**; VS.NET kept.
- バーゲンセール = **바겐세일**.
- 無線ユニット (kanji here) = **무선 유닛**, as むせんユニット.
- ガードマン = 경비원; ミナト = 항구 (항구의 CP호); 非常口 = 비상구; 鉄骨 = 철골.
- ガン (Shin's and Neo Mantle's gun) = **총**.
