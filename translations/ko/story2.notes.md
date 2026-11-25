# story2.json notes (Korean, text.3944-4296, kind story)

237 strings: every key in the range whose Japanese is not empty (116 keys are empty in
`ja.json` and stay out). Translated from the Japanese; `work/l10n/en/story2.json` read only for
context. Arc: Club Vanguard (Shin, Kei) -> Joyful Park (Neo Mantle, Robo Mantle) -> the love
letter and Yashichi -> Comet -> MV Land and Nanako's gun -> the C.O.F hideout -> Powered Lab.

Built by `work/l10n/ko/work/story2/build.py` from `work/l10n/ko/work/story2/story2_ko.py` (a
list of dialogue pages per entry; edit the .py and rerun from the repo root). The builder pads
every page but the last to 3 rows at 18 tiles (CF2 Mono 8, `{name:player}` counted as 3 tiles),
so page breaks fall where the Japanese has them. It also checks that the structural tags match
the source in order. The file has no `fonts` field, so core.json's font is kept on merge.

## Checks

- `build.py`: 237 strings, 0 problems, no page over 3 rows, no line that wraps. Widest lines:
  the 18-syllable laughs (as in the Japanese); the widest prose line is 17 tiles (text.4292).
- `tools/l10n/check.py work/l10n/ko/story2.json`: 0 errors, 0 warnings, no missing glyphs.
- `tools/l10n/merge_packs.py /tmp/ko_merge_test.json work/l10n/ko/core.json
  work/l10n/ko/story2.json`: 0 merge warnings, 0 errors; the 2 check warnings (text.896/898)
  come from core.json.
- Only Hangul and ASCII in the text: no Japanese, no 「」, no … or ～.
- Not looked at in the game: none of the recorded input scripts reaches these scenes.

## Particles after inserts

There is no 받침-dependent particle after `{name:player}`. The patterns used are
`{name:player} 선배/군/공`, `{name:player}의` (narration 4074/4128: `야시치와 {name:player}의
교제가 시작되었다/끝났다!`, with Yashichi's name moved to the front) and `{name:player}하고`
(Kei, 4224).

## Decisions

- Forms of address. Haruna: `씨` for adults (`네오망토 씨`, `케이 씨`, `신 씨`, `후와 씨`), `선배`
  for the hero. Neo Mantle: `{name:player} 군`, but **`하루나 양`** for Haruna, because `군` sounds
  wrong for a girl in Korean. Fuwa (どの): **`{name:player} 공`** and **`하루나 낭자`** (archaic,
  goes with 하오체). Yashichi (a first-year): `{name:player} 선배` both for `{name:player}さん` and
  for センパイ. Nanako: `네오망토 님` for ネオマント様, `너희들` for ユー達.
- Tics as in the glossary: Nanako `~와사` (about once per sentence), Robo Mantle (speaker 31)
  `~로보!`, Fuwa 하오체 + 소인, Kei light 경상도 (`~데이`, `~제`, `카믄`, `끼다`, `갈쳐 주꾸마`,
  `우짠 일이고`, self `내`, アタシら = `우리`), Comet elegant 해요체 with `~답니다`.
- Laughs: `후하하...` at the source's length (Neo Mantle), `푸하하...` for Kei's 3-row laugh.
  Jumping exit トォッ = `토옷!`. Rumble ドドド = `두두두...`. Beam (ずびびび～む) = `(즈비비비비비빔~!!)`.
  ズコッ = `꽈당!`. かくかくしかじか = `어쩌고저쩌고...`.
- Riku's noncommittal はぁ to Comet = `...네에...` (4151/4153/4161/4163).
- Narration (4074/4128) uses the written `~되었다/~끝났다` RPG-message style.
- Proverbs. 4150 義を見てせざるは勇なきなり = "의를 보고도 행하지 않으면 용기가 없는 것이다";
  4159 知識は力なり = "아는 것이 힘이다"; 4160 少年よ大志を抱け = "소년이여, 야망을 가져라";
  4164 壁に耳あり障子に目あり = the Korean proverb "낮말은 새가 듣고 밤말은 쥐가 듣고", plus
  "덤으로 전화엔 도청기".
- Idioms swapped for Korean ones. 4252 どこのウマのホネ = "어디서 굴러먹던 말 뼈다귀" (the same
  image exists in Korean). 4262 言ってるそばから = "호랑이도 제 말 하면 온다더니".
- 4104: Fuwa writes ねおまんと in hiragana, as an unfamiliar foreign word. Rendered as the
  old-fashioned spelling `"네오망또"`. Change it to `네오망토` if it reads like a typo.
- 4121 スパッと参上!スパッと解決! = `샤샥 등장! 샤샥 해결!` (keeps the repeated sound word).
- 4026 大人買い = `어른처럼 통 크게 지르는 거예요!!`.
- 部費 = `부비`, 部室 = `부실`.
- 4062 このこのぉ (teasing nudge) = `선배도 참~ 요요~!`.

## Puns

- 4246: 水も滴るいい男 (a very handsome man, literally "a fine man dripping with water"). Shin is
  soaking wet and gives himself away. Rendered as `"물오른 미남"이란 말도 있잖아?`: 물오르다
  means "at one's best" and literally has 물 (water) in it, so the slip still works.
- 4196: うみのママ (the mama who gave birth to it, about her robot) = `낳아 준 엄마`.

## Unsure

- 4245 follows a gap (4240-4244 are empty), as in the English notes: Haruna's question probably
  answers Shin's "handsome Neo Mantle" line (4252) shown before it in the game. The Korean reads
  either way.
- 4084 / 4085 and 4159 / 4160 are lose / win variants; translated each literally, so the order
  does not matter.
- `"나나코"라는 아이다` (4251, Kei): 아이다 here means 아이이다 ("a kid"), not 아이다 ("no"). The
  context makes it clear, but it could be changed to `"나나코"라 카는 아인데,`.

## Proposed glossary entries

- ゲンシぶんかいガン: 원자분해건
- ノーズイピリピリビーム: 뇌수 찌릿찌릿 빔
- ロボマントZERO: 로보망토ZERO
- カード・オブ・ファイターズ: 카드 오브 파이터즈 (expansion of C.O.F)
- B.O.Fのやかた: B.O.F의 저택
- カードファイターズ (the product VS.엔터테인먼트 sells, 4293): 카드파이터즈
- ハルナくん (Neo Mantle): 하루나 양; 〜どの (Fuwa): 〜 공 / 하루나 낭자
- 部費 / 部室: 부비 / 부실
