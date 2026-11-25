# story3.json notes (Korean story part 3: text.4297-5011, kind story)

Covers every `story` key in text.4297-5011 whose Japanese is not empty: 252 keys (the other
106 in the range are empty in the ROM and are left out). The two `story_menu` keys in the range
(5001, 5006) are in `core.json` and not repeated. Translated from `work/l10n/ja.json`; the
English part (`work/l10n/en/story3.json`) was read only for context.

Chapter content: Zett joins the Card Club, the CP party and the demo battle with Cap, Neo
Mantle / Robo Mantle stealing the cards, Kei's visit, Comet at Rooster Church, the Robo Mantle
army at VS.엔터테인먼트, 게임망토 레이디 vs. 로보망토 ZERO, the final battle with Sis, the
ending epilogue (4700-4836) and the clubroom practice lines (5000-5011).

Built by `work/l10n/ko/work/build_story3.py` from `work/l10n/ko/work/story3_ko.py` (the English
part's builder with the Korean font: pages separated by a pilcrow, a newline forces a row break,
each row word-wrapped to 18 tiles in CF2 Mono 8, each page padded to 3 rows so page breaks fall
where the Japanese has them, the source's leading `{speaker:N}` copied). Edit the .py and rerun
the builder from anywhere. `work/l10n/ko/work/story3_rows.txt` is a row dump of the final
build for reading (pages split by `||`, rows by `/`).

Checks:
- `python3 tools/l10n/check.py work/l10n/ko/story3.json`: 252 translated, 0 errors, 0 warnings,
  no missing glyphs.
- `merge_packs.py work/l10n/ko/work/s3merge.json work/l10n/ko/core.json work/l10n/ko/story3.json`:
  0 merge warnings, 0 errors, 2 check warnings (text.896/898, the known `core.json` ones).
- Every row was read after building; rows were re-broken by hand where a split fell between a
  name and its `씨`/`군`, or left a one-word tail (4301, 4355, 4384, 4403, 4431, 4507, 4519,
  4526, 4545, 4550, 4562, 4563, 4577, 4596-4598, 4611, 4616, 4700, 4741, 4770, 4790, 4800,
  4801, 4831).

Screenshots: **none of these scenes was seen in the game.** I ran `bot_zett` (with
`work/build-en` and `work/build-bot6-recomp`) and `bot_opp18` (with `work/build-bot10-recomp`)
through `cf2-l10n-shot` with the merged pack (`work/l10n/ko/shots/s3/`); the pack loaded
(1193 translated, 0 failed) and the audit reported 0 cells outside their area, but `bot_zett`
did not replay to the recorded win (the Zett duel was still at 3000/3000 HP past 37,800), so the
story scenes after it were not reached. I did not chase the replay timing further. The layout
is checked only by `check.py` and the builder (same rules as `src/game/l10n_layout.cpp`).

## Decisions

- **遊び** (what VS.엔터테인먼트 sells and Sis wants to erase) = **놀이** throughout (4461, 4463,
  4592-4597, 4611, 4700): "놀이란 놀이는 모두 이 세상에서 지워 버리려는 자", "놀이의 즐거움!".
  ヨリミチ (detour) = **샛길** (4594, 4597).
- Robo Mantle: `~로보!` after a plain 반말 sentence (glossary), also while disguised as Neo
  Mantle (speaker 31). 4509-4511 = 로보! / 로보로보! / 로보보보보!. The giveaway joke works as in
  Japanese: 4552 "로보로보 하는 게 무엇보다 확실한 증거!", 4554 "...\"로보\"? ...그러고 보니
  계속 그랬지...".
- Laughs as long as the Japanese, one row each: `후` + 16 × `하` + `!` (17.5 tiles; ふは…!),
  `오호호…!` for G. Lady (4547), `누아하하…!` for Torao (4519).
- Speaking names keep the puns: キャップ・コム = **캡 콤** (4390, 캡콤), シス・テム = **시스 템**
  (4592, 시스템), ゼット・C・デトロイト = **제트 C. 디트로이트** (4333).
- ゲーマントレディ in dialogue = **게임망토 레이디** (label text.3019 stays G.레이디), in line with
  네오망토 / 로보망토. ロボマントZERO = 로보망토 ZERO, ロボマント12号 = 로보망토 12호. At 4577 she
  says "선생님한테 멋진 모습 보여 줘야 해?", keeping the slip that gives away that she is Rip.
- ハニー = **허니** (Zett), ベイビーたち = 베이비들.
- Comet becoming a シスター (4730) = **시스터**, which keeps the echo of Sis's name (수녀님 would
  lose it).
- Proverbs and references: 将を射んと欲すれば先ず馬を射よ (4454) = "장수를 쏘려면 먼저 말을
  쏘라"; 備えあれば憂いなし (4474) = **유비무환**; ヒの中ミズの中 (4468) = 불 속이든 물 속이든;
  かくかくしかじか (4357) = 어쩌고저쩌고. 4483 「オレのあついコスモで」 (Saint Seiya) = "내
  소우주를 불태워서", the line Korean fans know ("소우주를 불태워라!").
- 4380 「{text:id}」他、10枚: the insert gets its own row, no quotes, followed by "등 10장입니다..."
  (등 needs no 받침 form; 외 10장 would read as "10 more").
- 4505-4507: 256 robots, "256은 딱 떨어지는 숫자다와사! 기본 중의 기본이다와사!" (binary joke kept).
- 4503 is speaker 0 (the player) in the ROM but just ロボ!; kept as "로보!" (probably a robot line
  with the wrong speaker in the original, same note as the English part).
- Particles after inserts avoided by rewording: `{name:player} 씨가` (4384), `{name:player}
  일행은` (4428), `{name:player}네가` (4443), `{name:player} 군!`, `{name:player} 선배는요`;
  `{text:id}` stands alone on its row. No `(이)가`-style forms were needed.
- Narration (speaker 128): plain written `~다/~했다` (4390, 4428, 4579). 4720 is labelled speaker
  128 but is Haruna's epilogue voice, so it is in her 해요체.
- Voices: Haruna 해요체 with `~요~` and talks about herself as 하루나; the hero 반말 to friends,
  해요체 to Rip, Comet and Kei; Rip childlike 반말, self 선생님; Zett smooth 반말 (처음
  뵙겠습니다 only for the formal greeting); Cap and Sis **하게체** (`~하게`, `~일세`, `자네`;
  the glossary says Sis is "polite", but his たまえ / ボク lines read as Cap's lofty 하게체, so
  the twins match); Neo Mantle 하게체/theatrical; Comet `~답니다`, `~드려요`; Kei light 경상도
  (`~데이`, `~아이다`, `뭐꼬`, `~예`, `~심더`, `그라믄`, `끼다`), polite to Rip
  (`안녕하십니꺼`, `~습니더`); Nanako `~와사!`; Torao rough; Dogo `~습죠`; Fuwa 하오체 with
  소인; Yashichi 해요체; G. Lady 해요체 to the hero (`{name:player} 군`).
- Forms of address per the glossary: ケイさん = 케이 씨 (from the hero and Haruna), コメットさん =
  코멧 씨, ゼットさん = 제트 씨 from Haruna, but **제트 님** from the screaming fan girls (4316,
  4321: fan register; 씨 sounded flat there). ～ちゃん dropped (토라오, 야시치, 나나코, Rip's
  "케이"). キャップくん / シスくん = 캡 군 / 시스 군. ガードマンさん = 경비원 아저씨들.
- 部室 = **동아리방** (4428, 5000).

## For the parent / other parts

- 5000-5005 are near copies of the clubroom practice lines text.5040-5044 (story part 4):
  5002 "그럼~... 렛츠! 카드배틀~!", 5003 "그래요~? 그럼 다른 데 가 볼까요~!", 5004 "에헤헤~!
  하루나가 이겼네요~! 야호~!", 5005 "하루나가 졌네요~! 그럼 상으로 이 카드를 드릴게요~!".
  Align with story4's wording when merging if they differ.
- If an earlier part settled a different hero-to-Kei address (e.g. 케이 누나) or a different
  word for 部室, align this part to it.

## Unsure

- 4301 あのクソオヤジ! = "그 망할 영감탱이!": probably the guard who threw the hero out.
- 4318 キュー… (the girl fainting) = "꼴까닥...".
- 4322 (ガラガラガラ…) = the sliding door, "(드르륵, 드르륵...)".
- 4381 カードコレクトゥァー = "카드 컬렉튜어" (playful drawn-out reading of コレクター), しょくし =
  촉: "카드 컬렉튜어의 촉이 근질근질해요~!".
- 4439 "그것도 그렇네... 고마워요, 케이 씨!" answers Kei's advice (4449); the script order does
  not show which line comes just before it.
- 4562 "전투 모드 발동로보!" is clipped (발동이다로보 would push the page to 4 rows); it reads as
  robot speech.
- 4740 激突三人組 = 격돌 3인조 (Torao, Dogo, Aso); align if an earlier part named them.
- 4741 テスト、マッカッカ = "시험지는 빨간 줄투성이" (red ink = failed).
- 4742 アソウさんの気ぐろう (気苦労) = 아소 씨의 마음고생.

## Proposed (glossary additions)

| Japanese | Korean | Note |
|---|---|---|
| ルースター教会 | 루스터 교회 | Comet's church (4450, 4730) |
| 激突三人組 | 격돌 3인조 | Torao, Dogo, Aso (4740) |
| ゲーマントレディ | 게임망토 레이디 | G. Lady's full name in dialogue |
| ロボマントZERO / 12号 | 로보망토 ZERO / 로보망토 12호 | |
| キャップ・コム / シス・テム | 캡 콤 / 시스 템 | full names, puns |
| ゼット・C・デトロイト | 제트 C. 디트로이트 | |
| ハニー | 허니 | Zett's word for every girl |
| VS.NET / DCせつぞく | VS.NET / DC 접속 | text.677 uses "DC 통신" for the error |
| 遊び (as a theme) | 놀이 | |
| ヨリミチ | 샛길 | Sis's word for play |
| 部室 | 동아리방 | |
| 双子の弟 | 쌍둥이 동생 | Sis |
