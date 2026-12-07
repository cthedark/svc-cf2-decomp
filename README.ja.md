[English](README.md) | 日本語 | [한국어](README.ko.md)

# cvs-cf2-decomp

『SNK vs. CAPCOM カードファイターズ2 エキスパンドエディション』(ネオジオポケットカラー、
SNK、2001年)を、お手持ちのカートリッジイメージから Windows・Linux・macOS 向けのネイティブ
プログラムとしてビルドするプロジェクトです。

<p align="center">
  <img src="docs/game-ja-1.png" alt="ジョイフル公園のストーリー場面(日本語)" width="48%">
  <img src="docs/game-ja-2.png" alt="カードバトル(日本語)" width="48%">
</p>

ゲームの TLCS-900/H 機械語を C++ に変換(静的リコンパイル、`src/recompiled/`)し、
普通のプログラム `cf2` としてコンパイルします。遊び心地はオリジナルと同じで、英語と韓国語の翻訳、アップス
ケール描画(2〜8倍)、CRT・液晶・走査線シェーダー、セーブ、ゲームパッド、ゲーム内の設定メニューを備えています。ゲームの
一部は読みやすい C++ に書き直している途中で、書き直した部分はそれぞれ元のコードと照合して
います。

このリポジトリにも配布パッケージにも ROM、BIOS、ゲームの素材は含まれていません。グラフィック、
テキスト、音楽、効果音は、`cf2` が実行時にお手持ちのカートリッジイメージから読み込みます。
ゲームのコードは C++ にリコンパイルした形(`src/recompiled/`)で含まれています。

## オリジナルからの改良点

オリジナルは 160x152 で描かれた日本語の携帯ゲームです。`cf2` はゲームそのものは変えずに、
次の機能を加えます。どれもゲーム内メニュー(F1)で切り替えられます。

- **翻訳。** 英語と韓国語を同梱しています。セリフだけでなく、ゲームが絵として描く文字も
  翻訳しました(上のスクリーンショット)。2倍以上では、より鮮明な16ピクセルのフォントで
  表示します。新しい言語は JSON ファイルと画像パックで作れます(`docs/l10n.md`)。
- **アップスケール(2〜8倍)。** 高解像度描画がビデオチップの状態をライン単位で読み、毎フレーム
  選んだ倍率で描き直すので、フレーム途中で変わる効果も正しく出ます。フィルタ `epx` は
  輪郭をなめらかにし、"Smooth layer edges" はレイヤーの境目も整えます。高解像度画像パックで
  アップスケールした絵に差し替えることもできます(`docs/upscale.md`)。

  <p align="center"><img src="docs/upscale-filters.png" alt="4倍のタイトルロゴ:元の絵、epx、epx とレイヤー境界の補正" width="100%"></p>

- **シェーダー。** RetroArch のオープンソースのシェーダーで、ブラウン管・液晶・走査線の
  見た目にできます。`crt-hyllian`、`crt-lottes`、`lcd3x`、`dot`、`scanlines-sine-abs` を
  同梱し、それぞれの設定はメニューで変えられます。シングルパスの GLSL シェーダーを自分で
  追加することもできます(`docs/playing.md` の "Shaders")。

  <p align="center"><img src="docs/shaders.png" alt="4倍のタイトルロゴ:シェーダーなしと、同梱の各シェーダー" width="100%"></p>

- **PC で遊ぶために。** 好きなウィンドウサイズや全画面(整数倍か画面いっぱい)、キーボードと
  ゲームパッド(ボタンの割り当て変更可)、早送り(Tab を押し続ける)、異常終了しても壊れない
  セーブ。どのディスプレイでも、ゲームは本体と同じ毎秒 59.95 フレームで動きます。

## ダウンロードしてプレイ

コンパイラは不要です。[Releases](https://github.com/cthedark/svc-cf2-decomp/releases) ページから、お使いのシステム用の
パッケージをダウンロードしてください: Windows(x64)、macOS(Apple シリコン)、Linux(x64、
arm64)。各コミットのビルドも Actions タブの各実行に添付されています。展開して `bin/cf2`
(Windows では `bin\cf2.exe`)を起動します。macOS ではプログラムが署名されていないため、
最初に展開したフォルダで `xattr -dr com.apple.quarantine .` を実行してください。あとは ROM
(下記)をウィンドウにドロップするか、O キーを押して選びます。詳しくはパッケージの
`README.txt` を参照してください。

## 必要なもの

- **カートリッジイメージ:** *SNK vs. Capcom - Card Fighters 2 - Expand Edition (Japan)*、
  2,097,152 バイトの `.ngc` ファイル。`python3 tools/rominfo.py rom/<ファイル>.ngc` で
  確認できます:

  | | |
  |---|---|
  | CRC32 | `CCBCFDA7` |
  | SHA-1 | `2c4fc8594f8ba2bf39e62fe8bcb79fc2df5a83b6` |

  `rom/` に置いてください(git の管理対象外)。BIOS は不要です(本体の BIOS はエミュレート
  しています)。
- **ソースからビルドする場合: C++20 コンパイラ、CMake 3.20 以上(SDL3 を自動ダウンロードするには 3.24 以上)、
  Python 3**(チェックとツール用。画像ツールのみ Pillow と numpy が必要)。
- **SDL3**(ゲームウィンドウ用)。インストールされていなければ CMake がダウンロードして
  ビルドします。

## ビルドとプレイ

ビルドは `src/recompiled/` にあるゲームのリコンパイル済みコード(約 29 MB の C++)を
コンパイルします(初回は数分かかります)。ビルドに ROM は不要で、必要なのはプレイ時だけです。
`-DCF2_ROM="rom/<your rom>.ngc"` を付けると、代わりに ROM からそのコードを再生成し、
`src/recompiled/` と一致するか確認します(`config/` や `src/game/hooks.txt` を変えたときだけ
必要です。`docs/building.md` を参照)。

**macOS**(Homebrew):

```
brew install cmake sdl3
cmake -S . -B build -DCMAKE_PREFIX_PATH=/opt/homebrew
cmake --build build -j8
./build/cf2
```

**Linux**(Ubuntu 24.04。他のディストリビューションでは同じパッケージを各名称で):

```
sudo apt-get install build-essential cmake ninja-build python3 libasound2-dev libpulse-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxtst-dev \
  libxkbcommon-dev libwayland-dev libegl-dev libgl-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/cf2
```

**Windows**(MSYS2、実機の Windows で確認済み): [MSYS2](https://www.msys2.org/) を
`C:\msys64` にインストールし、ROM を `rom\` に置いて、`tools\windows\build.cmd` をダブル
クリックします。必要なら CMake と Ninja を MSYS2 に入れ、ビルドとチェックを行い、ゲームを
`work\cf2-windows\bin\cf2.exe` に置きます(ログ: `work\build-win.log`)。Visual Studio
2022 でのビルドや Linux・macOS からのクロスビルドは `docs/building.md` を参照してください
(MSVC では CI がプッシュごとに ROM なしでビルドとテストをしています。ゲーム本体の
MSVC ビルドはまだ試していません)。

**インストール**(任意): `cmake --install build --prefix <フォルダ>` で
`<フォルダ>/bin/cf2` と、言語ファイル・画像パック・フォントが `<フォルダ>/share/cf2/` に
入ります。ビルドフォルダの `build/cf2` をそのまま実行してもかまいません。

### 遊び方

```
./build/cf2                                   # 一度起動すると ROM の場所を覚えます
./build/cf2 --lang lang/en.json --scale 4     # 英語(lang/ko.json: 韓国語)
./build/cf2 --scale 4 --filter epx --edges    # なめらかな 4 倍表示
```

- **キー:** 矢印キー、Z = A、X = B、Enter = オプション、F1 または Esc = メニュー、
  Tab = 早送り、F11 = フルスクリーン。ゲームパッドも使え、割り当ても変更できます。
- **メニュー(F1)** で言語、倍率、フィルター、音量、パック、キー割り当てを変更できます。
  設定はユーザーごとのフォルダの `cf2.ini` に、セーブは `saves/CCBCFDA7.sav` に保存され
  ます(場所は `cf2 --paths` で表示)。セーブは安全な方法で書き込むので、異常終了しても
  壊れません。
- **翻訳:** 英語と韓国語を同梱しています。テキスト(`lang/en.json`、`lang/ko.json`)と、
  画像として描かれた文字(`lang/gfx/en/`、`lang/gfx/ko/`)の両方です。`--scale 2` 以上では
  文字がより鮮明な 16 ピクセルのフォントになります。古いセーブで日本語で入力した名前は
  かなのまま表示されます。
- **画面:** `--scale N`(1〜8)、`--filter none|nearest|epx`(`epx` は輪郭をなめらかに)、
  `--edges`(レイヤーの境目もなめらかに)、`--hires PACK`(下記のツールで作るアップ
  スケール画像)。

遊び方の詳細(全オプション、設定ファイル、OS ごとのセーブの場所、トラブルシューティング):
`docs/playing.md`。ビルドの詳細(オプション、OS ごとの手順、クロスビルド):
`docs/building.md`(どちらも英語)。

## ビルドが正しいかの確認

```
(cd build && ctest)                           # 単体テスト。ROM は不要
./build/cf2-verify --rom "rom/<your rom>.ngc" --frames 47400 --input tests/inputs/story_duel.txt
./build/cf2-hires-check --rom "rom/<your rom>.ngc" --input tests/inputs/story_duel.txt --check cycle --frames 3000
```

- `cf2-verify` は、リコンパイルしたゲームと元のコードのインタープリタを、記録したストーリー
  と対戦のプレイで並べて動かし、毎フレーム比較します。`LOCKSTEP OK` と表示されれば正常です。
- `cf2-hires-check --check cycle` は、アップスケール描画が `nearest` フィルターで元の画面と
  まったく同じ絵を描くことを確かめます(違ってよいピクセルは 0)。
- `cf2-gamecheck --rom ROM --input tests/inputs/story_duel.txt --game all --poison` は、
  書き直した読みやすいルーチンをすべて元のコードの代わりに使ってゲームを進め、ゲームの
  内容がティックごとに変わらないことを確かめます。

これらは macOS(Apple シリコン)、Linux(x86-64 と arm64)、Wine 上の Windows、実機の
Windows(MSYS2)で通っています。

## 仕組み

| 層 | 場所 | 内容 |
|---|---|---|
| ハードウェアモデル | `src/cpu/`, `src/ngpc/` | 本体: MAME の TLCS-900/H CPU コア、タイマーと DMA、映像チップ(K2GE)、サウンド用 Z80 と PSG、カートリッジのフラッシュ、本プロジェクトで書いた BIOS の代替。Mednafen エミュレータとフレーム単位で一致します。 |
| 静的リコンパイラ | `src/recomp/`, `src/recomp_rt/` | `cf2-recomp` がビルド時に ROM の約 3,800 のルーチンを C++ に変換します。インタープリタと同じ命令表を使うので動作は同一です。命令の 99.6% がネイティブで動きます。 |
| 読みやすいゲームコード | `src/game/` | 解析が済んだ部分(テキスト、会話、メニュー、カーソル、名前入力、カード一覧と表示、タスク管理)を手で書いた C++ で、ROM のルーチンを一つずつ置き換えます。翻訳を使うとき、または `--readable` で有効になります。 |
| 翻訳 | `src/game/l10n*`, `lang/`, `tools/l10n/` | 言語ファイルだけでどの言語にも対応: フォント、改行、レイアウトの上書き、入力した名前、画像の文字。 |
| アップスケール | `src/hires/`, `tools/hires/` | 映像チップの走査線ごとの記録から毎フレームを N 倍で描き直します。フィルター、アップスケール画像パック、高解像度の文字。 |
| プレイヤー用アプリ | `src/apps/cf2/` | SDL3 のウィンドウ、設定、入力、セーブ、タイミング。 |
| ボット | `src/bot/` | ゲームの RAM を読んでストーリーを進める対戦ボット。テスト用プレイの記録と文字量の計測に使います。 |

方針・工程・決定事項: `docs/plan.md`。ROM について分かったことと根拠: `docs/findings.md`。

## ゲームを調べる・変えるためのツール

どのツールも ROM を読み、`work/`(git の管理対象外)にだけ書き込みます。

| 作業 | コマンドまたはフォルダ | 文書 |
|---|---|---|
| ROM の確認、英語ファンパッチが変える場所を見る(地図としてのみ使用) | `tools/rominfo.py`, `tools/ips_peek.py` | `docs/findings.md` |
| フォント、テキスト、カードデータ、カード画像、画面を抽出 | `tools/extract/{font,text,cards,tiles,screens}.py` | `docs/formats.md` |
| Ghidra で逆アセンブル(TLCS-900/H モジュール、関数一覧) | `tools/ghidra/run_analysis.sh` | `docs/environment.md`, `docs/notes-disassembly.md` |
| エミュレータを画面なしで実行(フレーム、RAM ダンプ、トレース、カバレッジ、ボット) | `build/ngpc-run --help` | `docs/notes-machine.md`, `docs/notes-coverage.md` |
| 記録したプレイ | `tests/inputs/`(`mkscript.py`、ボットの記録) | `tests/inputs/README.md` |
| 読みやすいコードを ROM と照合 | `cf2-fntest`, `cf2-gamecheck`, `tools/game/verify_all.sh`, `tools/game/mutate.py` | `docs/notes-game.md` |
| 翻訳: 書き出し、チェック、統合、疑似言語、完了テスト | `tools/l10n/` | `docs/l10n.md`, `docs/done-test.md` |
| 画像の文字: 一覧、置き換えパック、翻訳した画像パック | `tools/gfx/`, `tools/gfx/lang/` | `docs/text-graphics.md` |
| アップスケール画像パック: 書き出し、拡大(内蔵または手持ちのアップスケーラ)、作成 | `tools/hires/` | `docs/upscale.md` |
| 対戦ボット | `build/ngpc-run --bot story`, `tools/bot/` | `docs/notes-duel.md` |

文書はすべて英語です。

## リポジトリの構成

```
src/            プログラム: cpu/ ngpc/ recomp/ recomp_rt/ game/ gfx/ hires/ bot/ apps/
tools/          Python とシェルのツール(上の表を参照)
tests/          単体テストと tests/inputs/(記録したプレイ)
lang/           言語ファイル(en、ko、サンプル)と画像パック(lang/gfx/)
translations/   英語と韓国語の用語集、翻訳方針、メモ
config/         ROM についての事実: 関数一覧、文字表、BIOS 呼び出し
third_party/    同梱したコードとフォント(それぞれにライセンス)
docs/           手引きと調査記録
cmake/, .github/  ビルド補助と CI
rom/, work/, build/   ROM、ツールの出力、ビルドの出力(いずれも git の管理対象外)
```

## git に入っているもの

コミットしているもの: 本プロジェクトのコード、文書、ROM についての事実(アドレス、形式、
ハッシュ、関数一覧)、記録したプレイ、英語と韓国語の翻訳とその画像パック。コミットしない
もの: ROM、BIOS、ファン翻訳パッチ、日本語のテキスト、抽出した素材、生成コード、セーブ、
アップスケール画像パック。同梱したコードとフォントのライセンスは各 `third_party/<名前>/`
フォルダにあります。

## 現状と既知の制限

- ストーリーを最後まで遊べます。ボットでエンディングまで、Windows では手で確認しました。
- 読みやすいコードはテキストとメニューの仕組み、カード画面まで。対戦ルールと AI はまだ
  リコンパイルした元のコードです。
- 通信ケーブル対戦(VS. NET)はエミュレートしていません。
- 未確認: ゲーム本体の MSVC ビルド(それ以外は CI が MSVC でビルド・テスト)、実機
  デスクトップ上の Linux、macOS と Linux での実際のゲームパッド。
- 詳細: `docs/plan.md`(工程ごとの状況)と各 `docs/notes-*.md` の未解決事項。

## 文書

- `docs/playing.md`, `docs/building.md`: プレイヤー向けとビルドする人向け。
- `docs/plan.md`, `docs/findings.md`: 方針、決定事項、状況、調査記録。
- `docs/l10n.md`, `docs/text-graphics.md`, `docs/done-test.md`, `translations/`: 翻訳者向け。
- `docs/upscale.md`: アップスケール描画と画像パック。
- `docs/formats.md`: テキスト、カード、画像、RAM の形式。
- `docs/research.md`, `docs/environment.md`: 参考資料、ライセンス、ツールの準備。
- `docs/notes-*.md`: 分野ごとの調査記録。

## クレジット

MAME の TLCS-900/H・TMP95C061・T6W28 のコード(BSD-3)、superzazu の Z80 コア(MIT)、
stb_image(パブリックドメイン / MIT)、Lee Minseo 氏の Galmuri から変換したフォント
(SIL OFL)を使用しています。エミュレータの ares と Mednafen を参照用に使い、
[Sonic-Pocket](https://github.com/GLITCHKISS/Sonic-Pocket) がネオジオポケットカラーの
ゲームを静的リコンパイルできることを示してくれました。『SNK vs. CAPCOM カードファイターズ2』は
© SNK 2001、© MOTO KIKAKU、© CAPCOM CO., LTD. 2001 です。本プロジェクトはこれらの会社とは
関係ありません。
