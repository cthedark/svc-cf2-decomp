# profiles.json notes (Korean, card profiles text.2501-2924)

424 strings: every `card_profile` key with Japanese (text.2500 is empty in the ROM and is left
out). Translated from `work/l10n/ja.json`; the English pack was not used as a source.
Generated from `work/l10n/ko/work/profiles_ko.txt` (one card per line, `N|row1|row2|row3`) by
`work/l10n/ko/work/build_profiles.py` (run from the repo root; it prints rows over 18 tiles,
missing glyphs and missing cards). `profiles_dump.py` wrote the source list
`profiles_src.txt` (card number, Korean card name, Japanese rows).

Checks: `check.py work/l10n/ko/profiles.json`: 0 errors, 0 warnings. `merge_packs.py` with
core.json: 0 errors, only core's 2 known warnings (text.896/898). Every row is at most 18
tiles in CF2 Mono 8; no character is missing from cf2mono8 or cf2hi16.

Screenshot: `work/l10n/ko/work/prof_shots/cards_screens` (merged test pack
`work/l10n/ko/work/prof_test.json`, cards_screens with deck_save.sav, every 60 frames). The
card viewer's character text page shows card 4 (마이) as 시라누이류의 후계자, / 변화무쌍한
"쿠노이치" / 〈아랑전설 시리즈〉, with nothing cut (`work/l10n/ko/work/prof_zoom.png`). This
script reaches only that card's profile.

## Layout

- The Japanese layout is kept: 3 rows of at most 18 tiles each, with explicit `{br}`.
  Character cards (1-320): rows 1-2 are the blurb, row 3 the series label. AC/RE cards
  (321-424): row 1 is the cast label, then the text.
- Series and cast labels stay in 〈...〉, as in the Japanese. Both pack fonts have 〈〉; the
  longest label, 〈스트리트 파이터 시리즈〉, is 16 tiles. If the parent wants the glossary's
  ASCII-only rule here too, replace 〈〉 with `<>` (half a tile each).
- 「」 speech becomes ASCII `"..."`. When a quote runs onto the next row, that row starts
  with one space, matching the Japanese 　 indent.
- Speaker labels inside quotes (71, 72, 345, 348, 366, 371, 378) are padded with spaces so
  the quotes line up, as the Japanese does.
- Illustrator cards: `〈일러스트:TONKO〉` etc. Names are kept as written, and the full-width
  space in SENRI　KITA / MAEDA　SHIMA becomes a normal space.
- Ligature glyphs are written out: `M{g:r.}` -> `Mr.` (138), `N{g:o.}` -> 넘버 (375), and the
  long dash `{g:0x1E6}` -> `-` or `~` (391 T-렉스, 404 쿄-1/쿄-2, 388 "오~라 스파~~크!!").
- 386 (낙제): the Japanese ends with a stray `{br}` (an empty 4th row). I dropped it, as the
  English pack did. 53, 171, 204 and 234 keep the empty middle or last row the Japanese has.
  417's doubled 」」 typo is not copied.

## Names and series

Card and series names follow glossary.md. In-text references use the glossary spellings:
キム = 김갑환 (6, 71, 72, 147), チャン = 장거한, チョイ = 최번개, さいしゅう = 사이슈 (83), ゴウキ
= 고우키, ベガ = 베가, ムクロ = 무쿠로, コブン = 코붕, シャドルー = 섀도루, ネスツ/NESTS =
네스츠/NESTS (written as in the Japanese). Choices for series labels:

- BURIKIーONE -> 〈BURIKI-ONE〉; ATHENA -> 〈아테나〉; CAPCOM　VS.　SNK2 -> 〈CAPCOM VS. SNK 2〉.
- にじいろちょうのキセキ (279) -> 〈퀴즈 나나이로 드림즈〉 (the glossary's series name; the
  Japanese label is the game's subtitle).
- ディノクライシスシリーズ -> 〈디노 크라이시스 시리즈〉 (the Japanese says シリーズ).
- 350 〈カエデ〉 (katakana = awakened Kaede) -> 〈각성 카에데〉, to match the card name 각성카에데.

## Voices kept

- Terry's "OK!!"; Joe's and Dan's bragging (이 몸이 바로 댄이다!); Choi's lackey 습죠 tic
  (재수 없습죠~!, matching his ability 썰어드립죠!).
- Kansai speakers in light 경상도: Tsugumi 고~맙~심~니~데~이~!, Akari 잘 부탁한데이 / 안 계신
  기가~?, Ponta 비밀이데이, 409 Yusa 아이다, 내가 먼저데이!!. Hitokata 서럽데이~ (뻥).
- Karin's lofty ですわ as 해요/랍니다 (않는답니다!); Rolento's speech with 본관; Devilot's
  のじゃ as 노라/이니라; Jubei, Genbu and Kuroko in archaic speech.
- Anakaris's echo ささげよ -> 바쳐라 / 쳐라쳐라쳐라...; Zabel 쌩쌩하게 죽어 있다고오!; Bishamon
  베어도 부족하도다!!.
- Sodom's mangled English stays in Latin ("OH MAY DAY TWO!"), with the gag line 번역: 해냈다고!.
- Fur and Felicia's cat ending 냥; Neo Poke's にょ -> 뇨; the Hoehoe gag "구엑"
  (번역:집어먹기는안돼), with no spaces like the Japanese katakana; Mint's それくれろ? = 그거
  주라? (the card name).
- Q-Bee (227): the Japanese all-katakana hive speech cannot be shown in Hangul; I used a
  flat, repetitive line (동료, 동료! 당신도 동료가 되는 거예요...!).
- Koryu (334): the Japanese mixes kana oddly; I used broken, comma-chopped phrasing instead.
- Freeman (133): めされろ (召される, "be called to heaven") -> 승천해랏!!.
- 148 ムチ子 -> 채찍순이; 246 バンチョウ (school boss) -> 짱 (반장 is taken by card 299
  いいんちょう); 301 スケバン -> 여자 짱.

Puns not kept: 321 ファイト100倍 (an Anpanman catchphrase) is plain 파이트 100배!; 372
ツープラトン is the card name 합동공격.

## Unsure (my own reading or transliteration; please check)

- Cast labels for cameo characters that have no card: 화이트 (324), 셰리&G 제2형태 (325), 탄후루
  (326, Tung Fu Rue), 마리 미야비 (327), 코류 (334), 리퍼&호퍼 (335), 샐리 (342), 하즈키 (343,
  394), 란&메구미 (347), 퓨어&퍼 (348), 쿠로코~완후 (351), 미즈키 (355), 지거 (358), 에피 (359),
  배시/프랑코 배시 (360), 린츠 (362), 포이즌 (363), LR기체&로보아미 맥시마 (364: LR自機 = the
  Last Resort player ship), 엘리자&켄&멜 (366), 릴리 (367), 모모 (368, spelled like card 300), 오메가 루갈 (369), 아니타 (373), 나가레 (374), 데빌롯 일당 (375), 네오&지오
  (378), 츠쿠시 (379), 햐쿠타로 (381), 코테츠 (382), 로보아미 맥시마&록키 (387), 이름 없는
  도전자 (333, 388: Forgotten Worlds), 키리시마 쇼 (389), 바레타&용병 (393), 손손&톤톤 (395),
  네오포케&카이비토 (396), 카가리비 (402), 어스퀘이크 (405), 마나리 (408), 유사 (409), 플레어
  (411), 진신잔 (412: チン = 진, as in 진겐사이), 클론 쿄 (413), 현무의 노인 (414: げんぶのおきな),
  잭 터너 (415), 세실 (416), 루&시바 (417), 완&호에호에 (418), 톤푸&베이푸&시푸 (419), 티아라
  (420), 마키&멜 (422: マーキー, not card 304 マキ), 민트 (423).
- 394 サウスジェイフンたい -> 사우스재훈대 (apparently a cheer squad named after Jae Hoon).
- 410 かいていユガ read as 海底 -> 해저 유가.
- 238 アイスラーン -> 아이스란; 236 グリーディア -> 그리디아; 240 フォンウー -> 퐁우.
- 140 はぎょうさんじんしゅう read as 覇業三人衆 -> 패업삼인중.
- 139 おにわ番しゅう -> 오니와반슈 (御庭番衆).
- 97 しきょう (死狂) -> 사광; 人きり -> 살인검객.
- 203 ちょうこうは (超硬派) -> 초강경파.
- 25 ラ・モール -> 라 모르 (King's bar).
- 7 Pちゃん -> P짱: kept as the chick's name, although the glossary otherwise drops ちゃん
  outside 롤짱.
- 382 Kotetsu's odd デス ending -> ~임다 (a quirky ending; 데스 would read as "death").
- 412 Chin's でしゅ lisp -> 돈방석이에융!.

## Proposed (for the glossary)

- 〈...〉 kept for profile series and cast labels (both pack fonts have the glyphs).
- 番長 / スケバン = 짱 / 여자 짱; ムチ子 = 채찍순이.
- 御庭番衆 = 오니와반슈; 新選組 = 신선조 (also in core); 黄泉 = 황천.
