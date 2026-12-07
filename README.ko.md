[English](README.md) | [日本語](README.ja.md) | 한국어

# cvs-cf2-decomp

《SNK vs. CAPCOM 카드 파이터즈 2 익스팬드 에디션》(네오지오 포켓 컬러, SNK, 2001년)을
가지고 있는 카트리지 이미지로 Windows, Linux, macOS용 네이티브 프로그램으로 빌드하는
프로젝트입니다.

<p align="center">
  <img src="docs/game-ko-1.png" alt="조이풀 공원의 스토리 장면(한국어)" width="48%">
  <img src="docs/game-ko-2.png" alt="카드 배틀(한국어)" width="48%">
</p>

게임의 TLCS-900/H 기계어를 C++로 변환(정적 리컴파일, `src/recompiled/`)하고, 일반
프로그램 `cf2`로 컴파일합니다. 원작과 똑같이 플레이할 수 있고, 영어·한국어 번역, 업스케일 렌더러
(2~8배), CRT·LCD·스캔라인 셰이더, 세이브, 게임패드, 게임 내 설정 메뉴를 갖추고 있습니다. 게임의 일부는 읽기 쉬운
C++로 다시 쓰는 중이며, 다시 쓴 부분은 하나하나 원래 코드와 대조해 검증합니다.

이 저장소와 배포 패키지에는 ROM, BIOS, 게임 소재가 들어 있지 않습니다. 그래픽, 텍스트,
음악, 효과음은 `cf2`가 실행할 때 가지고 있는 카트리지 이미지에서 읽어 옵니다. 게임 코드는
C++로 리컴파일한 형태(`src/recompiled/`)로 들어 있습니다.

## 원작보다 나아진 점

원작은 160x152 해상도의 일본어 휴대용 게임입니다. `cf2`는 게임은 그대로 두고 다음을
더합니다. 모두 게임 내 메뉴(F1)에서 켜고 끌 수 있습니다.

- **번역.** 영어와 한국어가 들어 있습니다. 대사뿐 아니라 게임이 그림으로 그리는 글자도
  번역했습니다(위 스크린샷). 2배 이상에서는 더 선명한 16픽셀 글꼴로 나옵니다. 새 언어는
  JSON 파일과 그림 팩으로 만들 수 있습니다(`docs/l10n.md`).
- **업스케일 2~8배.** 고해상도 렌더러가 비디오 칩의 상태를 줄 단위로 읽어 매 프레임을
  고른 배율로 다시 그리므로, 프레임 도중에 바뀌는 효과도 그대로 나옵니다. 필터 `epx`는
  가장자리를 부드럽게 하고, "Smooth layer edges"는 레이어가 만나는 곳까지 다듬으며,
  고해상도 그림 팩으로 업스케일한 그림을 쓸 수도 있습니다(`docs/upscale.md`).

  <p align="center"><img src="docs/upscale-filters.png" alt="4배로 본 타이틀 로고: 원본, epx, epx와 레이어 가장자리 다듬기" width="100%"></p>

- **셰이더.** RetroArch의 오픈 소스 셰이더로 CRT, LCD, 스캔라인 느낌을 냅니다.
  `crt-hyllian`, `crt-lottes`, `lcd3x`, `dot`, `scanlines-sine-abs`가 들어 있고, 각각의
  설정을 메뉴에서 바꿀 수 있으며, 단일 패스 GLSL 셰이더를 직접 추가할 수도 있습니다
  (`docs/playing.md`의 "Shaders").

  <p align="center"><img src="docs/shaders.png" alt="4배로 본 타이틀 로고: 셰이더 없이, 그리고 들어 있는 셰이더마다" width="100%"></p>

- **PC에서 플레이.** 원하는 창 크기나 전체 화면(정수 배율 또는 화면에 맞춤), 키보드와
  게임패드(버튼 재설정 가능), 빨리 감기(Tab 누르고 있기), 그리고 프로그램이 비정상
  종료해도 깨지지 않게 저장되는 세이브. 게임은 어떤 화면에서든 원래 기기의 초당
  59.95프레임으로 돌아갑니다.

## 내려받아 플레이하기

컴파일러는 필요 없습니다. [Releases](https://github.com/cthedark/svc-cf2-decomp/releases) 페이지에서 사용하는 시스템용
패키지를 내려받으세요: Windows(x64), macOS(Apple 실리콘), Linux(x64, arm64). 커밋마다 만든
빌드도 Actions 탭의 각 실행에 첨부되어 있습니다. 압축을 풀고 `bin/cf2`(Windows에서는
`bin\cf2.exe`)를 실행합니다. macOS에서는 프로그램에 서명이 없으므로, 먼저 압축을 푼 폴더에서
`xattr -dr com.apple.quarantine .`을 실행하세요. 그다음 ROM(아래)을 창에 끌어다 놓거나 O 키를
눌러 고르면 됩니다. 자세한 내용은 패키지의 `README.txt`를 보세요.

## 필요한 것

- **카트리지 이미지:** *SNK vs. Capcom - Card Fighters 2 - Expand Edition (Japan)*,
  2,097,152바이트 `.ngc` 파일. `python3 tools/rominfo.py rom/<파일>.ngc`로 확인할 수
  있습니다.

  | | |
  |---|---|
  | CRC32 | `CCBCFDA7` |
  | SHA-1 | `2c4fc8594f8ba2bf39e62fe8bcb79fc2df5a83b6` |

  `rom/`에 넣으세요(git 관리 대상 아님). BIOS는 필요 없습니다(본체 BIOS는 에뮬레이션합니다).
- **직접 빌드할 때: C++20 컴파일러, CMake 3.20 이상(SDL3를 자동으로 내려받으려면 3.24 이상), Python 3**
  (검사와 도구용. 그림 도구에만 Pillow와 numpy가 필요합니다).
- **SDL3**(게임 창). 설치되어 있지 않으면 CMake가 내려받아 빌드합니다.

## 빌드와 플레이

빌드는 `src/recompiled/`에 있는 게임의 리컴파일된 코드(약 29MB의 C++)를 컴파일합니다(처음에는
몇 분 걸립니다). 빌드에는 ROM이 필요 없고, 플레이할 때만 필요합니다.
`-DCF2_ROM="rom/<your rom>.ngc"`를 주면 대신 ROM에서 그 코드를 다시 생성하고
`src/recompiled/`와 같은지 확인합니다(`config/`나 `src/game/hooks.txt`를 바꿨을 때만 필요합니다.
`docs/building.md` 참고).

**macOS**(Homebrew):

```
brew install cmake sdl3
cmake -S . -B build -DCMAKE_PREFIX_PATH=/opt/homebrew
cmake --build build -j8
./build/cf2
```

**Linux**(Ubuntu 24.04. 다른 배포판은 같은 패키지를 각 배포판의 이름으로):

```
sudo apt-get install build-essential cmake ninja-build python3 libasound2-dev libpulse-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxtst-dev \
  libxkbcommon-dev libwayland-dev libegl-dev libgl-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/cf2
```

**Windows**(MSYS2, 실제 Windows에서 확인함): [MSYS2](https://www.msys2.org/)를
`C:\msys64`에 설치하고, ROM을 `rom\`에 넣은 뒤 `tools\windows\build.cmd`를 더블클릭합니다.
필요하면 CMake와 Ninja를 MSYS2에 설치하고, 빌드와 검사를 한 뒤, 게임을
`work\cf2-windows\bin\cf2.exe`에 둡니다(로그: `work\build-win.log`). Visual Studio 2022
빌드와 Linux·macOS에서의 크로스 빌드는 `docs/building.md`를 보세요(MSVC로는 CI가 푸시할
때마다 ROM 없이 빌드하고 테스트합니다. 게임 본체의 MSVC 빌드는 아직 해 보지 않았습니다).

**설치**(선택): `cmake --install build --prefix <폴더>`로 `<폴더>/bin/cf2`와 함께 언어
파일, 그림 팩, 글꼴이 `<폴더>/share/cf2/`에 설치됩니다. 빌드 폴더의 `build/cf2`를 바로
실행해도 됩니다.

### 플레이 방법

```
./build/cf2                                   # 처음 한 번 실행하면 ROM 위치를 기억합니다
./build/cf2 --lang lang/ko.json --scale 4     # 한국어(lang/en.json: 영어)
./build/cf2 --scale 4 --filter epx --edges    # 부드러운 4배 화면
```

- **키:** 방향키, Z = A, X = B, Enter = 옵션, F1 또는 Esc = 메뉴, Tab = 빨리 감기,
  F11 = 전체 화면. 게임패드도 쓸 수 있고 버튼 배치도 바꿀 수 있습니다.
- **메뉴(F1)** 에서 언어, 배율, 필터, 음량, 팩, 키 배치를 바꿀 수 있습니다. 설정은
  사용자별 폴더의 `cf2.ini`에, 세이브는 `saves/CCBCFDA7.sav`에 저장됩니다(위치는
  `cf2 --paths`로 확인). 세이브는 안전하게 기록되므로 프로그램이 비정상 종료돼도 깨지지
  않습니다.
- **번역:** 영어와 한국어가 들어 있습니다. 텍스트(`lang/en.json`, `lang/ko.json`)와
  그림으로 그려진 글자(`lang/gfx/en/`, `lang/gfx/ko/`) 모두입니다. `--scale 2` 이상에서는
  글자가 더 선명한 16픽셀 글꼴로 나옵니다(한국어는 2배 이상을 권장합니다). 예전 세이브에서
  일본어로 입력한 이름은 가나 그대로 나옵니다.
- **화면:** `--scale N`(1~8), `--filter none|nearest|epx`(`epx`는 윤곽을 부드럽게),
  `--edges`(레이어 경계도 부드럽게), `--hires PACK`(아래 도구로 만드는 업스케일 그림).

플레이 방법의 자세한 내용(모든 옵션, 설정 파일, OS별 세이브 위치, 문제 해결):
`docs/playing.md`. 빌드의 자세한 내용(옵션, OS별 절차, 크로스 빌드): `docs/building.md`
(둘 다 영어).

## 빌드가 제대로 됐는지 확인하기

```
(cd build && ctest)                           # 단위 테스트. ROM 필요 없음
./build/cf2-verify --rom "rom/<your rom>.ngc" --frames 47400 --input tests/inputs/story_duel.txt
./build/cf2-hires-check --rom "rom/<your rom>.ngc" --input tests/inputs/story_duel.txt --check cycle --frames 3000
```

- `cf2-verify`는 리컴파일한 게임과 원래 코드를 실행하는 인터프리터를, 녹화해 둔 스토리와
  대전 플레이로 나란히 돌리며 매 프레임 비교합니다. `LOCKSTEP OK`가 나오면 정상입니다.
- `cf2-hires-check --check cycle`은 업스케일 렌더러가 `nearest` 필터에서 원래 화면과
  똑같은 그림을 그리는지 확인합니다(달라도 되는 픽셀은 0개).
- `cf2-gamecheck --rom ROM --input tests/inputs/story_duel.txt --game all --poison`은
  다시 쓴 읽기 쉬운 루틴을 모두 원래 코드 대신 써서 게임을 진행하고, 게임 내용이 틱마다
  똑같은지 확인합니다.

이 검사들은 macOS(애플 실리콘), Linux(x86-64와 arm64), Wine 위의 Windows, 실제
Windows(MSYS2)에서 통과했습니다.

## 동작 원리

| 층 | 위치 | 내용 |
|---|---|---|
| 하드웨어 모델 | `src/cpu/`, `src/ngpc/` | 본체: MAME의 TLCS-900/H CPU 코어, 타이머와 DMA, 영상 칩(K2GE), 사운드용 Z80과 PSG, 카트리지 플래시, 이 프로젝트에서 작성한 BIOS 대체물. Mednafen 에뮬레이터와 프레임 단위로 일치합니다. |
| 정적 리컴파일러 | `src/recomp/`, `src/recomp_rt/` | `cf2-recomp`가 빌드할 때 ROM의 약 3,800개 루틴을 C++로 변환합니다. 인터프리터와 같은 명령어 표를 쓰므로 동작이 똑같습니다. 명령어의 99.6%가 네이티브로 실행됩니다. |
| 읽기 쉬운 게임 코드 | `src/game/` | 분석이 끝난 부분(텍스트, 대화, 메뉴, 커서, 이름 입력, 카드 목록과 보기, 작업 스케줄러)을 손으로 쓴 C++로 ROM 루틴을 하나씩 대체합니다. 번역을 쓸 때나 `--readable`로 켜집니다. |
| 번역 | `src/game/l10n*`, `lang/`, `tools/l10n/` | 언어 파일 하나로 어떤 언어든: 글꼴, 줄바꿈, 레이아웃 조정, 입력한 이름, 그림 글자. |
| 업스케일 | `src/hires/`, `tools/hires/` | 영상 칩의 주사선별 기록으로 매 프레임을 N배로 다시 그립니다. 필터, 업스케일 그림 팩, 고해상도 글자. |
| 플레이어용 앱 | `src/apps/cf2/` | SDL3 창, 설정, 입력, 세이브, 타이밍. |
| 봇 | `src/bot/` | 게임 RAM을 읽어 스토리를 진행하는 대전 봇. 테스트용 플레이 녹화와 문장 길이 측정에 씁니다. |

방침, 단계, 결정 사항: `docs/plan.md`. ROM에 대해 알아낸 것과 근거: `docs/findings.md`.

## 게임을 조사하고 바꾸는 도구

모든 도구는 ROM을 읽고 `work/`(git 관리 대상 아님)에만 씁니다.

| 작업 | 명령 또는 폴더 | 문서 |
|---|---|---|
| ROM 확인, 영어 팬 패치가 바꾸는 위치 보기(지도로만 사용) | `tools/rominfo.py`, `tools/ips_peek.py` | `docs/findings.md` |
| 글꼴, 텍스트, 카드 데이터, 카드 그림, 화면 추출 | `tools/extract/{font,text,cards,tiles,screens}.py` | `docs/formats.md` |
| Ghidra로 역어셈블(TLCS-900/H 모듈, 함수 목록) | `tools/ghidra/run_analysis.sh` | `docs/environment.md`, `docs/notes-disassembly.md` |
| 에뮬레이터를 화면 없이 실행(프레임, RAM 덤프, 트레이스, 커버리지, 봇) | `build/ngpc-run --help` | `docs/notes-machine.md`, `docs/notes-coverage.md` |
| 녹화한 플레이 | `tests/inputs/`(`mkscript.py`, 봇 녹화) | `tests/inputs/README.md` |
| 읽기 쉬운 코드를 ROM과 대조 | `cf2-fntest`, `cf2-gamecheck`, `tools/game/verify_all.sh`, `tools/game/mutate.py` | `docs/notes-game.md` |
| 번역: 내보내기, 검사, 병합, 의사 언어, 완료 테스트 | `tools/l10n/` | `docs/l10n.md`, `docs/done-test.md` |
| 그림 글자: 목록, 교체 팩, 번역한 그림 팩 | `tools/gfx/`, `tools/gfx/lang/` | `docs/text-graphics.md` |
| 업스케일 그림 팩: 내보내기, 확대(내장 또는 직접 설치한 업스케일러), 만들기 | `tools/hires/` | `docs/upscale.md` |
| 대전 봇 | `build/ngpc-run --bot story`, `tools/bot/` | `docs/notes-duel.md` |

문서는 모두 영어입니다.

## 저장소 구성

```
src/            프로그램: cpu/ ngpc/ recomp/ recomp_rt/ game/ gfx/ hires/ bot/ apps/
tools/          Python과 셸 도구(위 표 참고)
tests/          단위 테스트와 tests/inputs/(녹화한 플레이)
lang/           언어 파일(en, ko, 샘플)과 그림 팩(lang/gfx/)
translations/   영어·한국어 용어집, 번역 지침, 메모
config/         ROM에 관한 사실: 함수 목록, 문자 표, BIOS 호출
third_party/    포함한 코드와 글꼴(각각 라이선스 포함)
docs/           안내서와 조사 기록
cmake/, .github/  빌드 도우미와 CI
rom/, work/, build/   ROM, 도구 출력, 빌드 출력(모두 git 관리 대상 아님)
```

## git에 들어 있는 것

커밋한 것: 이 프로젝트의 코드, 문서, ROM에 관한 사실(주소, 형식, 해시, 함수 목록), 녹화한
플레이, 영어·한국어 번역과 그 그림 팩. 커밋하지 않는 것: ROM, BIOS, 팬 번역 패치, 일본어
텍스트, 추출한 자료, 생성된 코드, 세이브, 업스케일 그림 팩. 포함한 코드와 글꼴의
라이선스는 각 `third_party/<이름>/` 폴더에 있습니다.

## 현재 상태와 알려진 한계

- 스토리를 끝까지 플레이할 수 있습니다. 봇으로 엔딩까지, Windows에서는 직접 손으로
  확인했습니다.
- 읽기 쉬운 코드는 텍스트와 메뉴 시스템, 카드 화면까지입니다. 대전 규칙과 AI는 아직
  리컴파일한 원래 코드입니다.
- 통신 케이블 대전(VS. NET)은 에뮬레이션하지 않습니다.
- 아직 확인하지 못한 것: 게임 본체의 MSVC 빌드(나머지는 CI가 MSVC로 빌드·테스트), 실제
  데스크톱의 Linux, macOS와 Linux에서의 실제 게임패드.
- 자세한 내용: `docs/plan.md`(단계별 상태)와 각 `docs/notes-*.md`의 미해결 사항.

## 문서

- `docs/playing.md`, `docs/building.md`: 플레이어용과 빌드하는 사람용.
- `docs/plan.md`, `docs/findings.md`: 방침, 결정 사항, 상태, 조사 기록.
- `docs/l10n.md`, `docs/text-graphics.md`, `docs/done-test.md`, `translations/`: 번역자용.
- `docs/upscale.md`: 업스케일 렌더러와 그림 팩.
- `docs/formats.md`: 텍스트, 카드, 그림, RAM 형식.
- `docs/research.md`, `docs/environment.md`: 참고 자료, 라이선스, 도구 준비.
- `docs/notes-*.md`: 분야별 조사 기록.

## 크레디트

MAME의 TLCS-900/H·TMP95C061·T6W28 코드(BSD-3), superzazu의 Z80 코어(MIT),
stb_image(퍼블릭 도메인 / MIT), 이민서 님의 Galmuri에서 변환한 글꼴(SIL OFL)을
사용합니다. 에뮬레이터 ares와 Mednafen을 참고용으로 썼고,
[Sonic-Pocket](https://github.com/GLITCHKISS/Sonic-Pocket)이 네오지오 포켓 컬러 게임을
정적 리컴파일할 수 있음을 보여 주었습니다. 《SNK vs. CAPCOM 카드 파이터즈 2》는
© SNK 2001, © MOTO KIKAKU, © CAPCOM CO., LTD. 2001입니다. 이 프로젝트는 이 회사들과
관계가 없습니다.
