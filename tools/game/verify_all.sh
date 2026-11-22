#!/bin/sh
# Function-level (cf2-fntest) and game-level (cf2-gamecheck --poison) checks of
# every src/game routine (text, card, dialogue, window, task, list) over every
# tests/inputs script, plus the ROM-free cf2-game-tests. Needs the saves that
# tools/game/run_cov.sh writes. Logs go to work/game/verify/. Known: task.run_list
# fails a few cf2-fntest entries (ROM calls see BIOS/flash state the scratch
# machine already advanced; docs/notes-game.md 2026-11-22).
#   BUILD=work/build-game BUILD_RECOMP=work/build-game-recomp tools/game/verify_all.sh [fntest|gamecheck]
cd "$(dirname "$0")/../.." || exit 1
ROM=${ROM:-$(ls rom/*.ngc | head -1)}
BUILD=${BUILD:-work/build-game}
BUILD_RECOMP=${BUILD_RECOMP:-work/build-game-recomp}
I=tests/inputs
O=work/game/verify
PIN=2006e3,2006e7,200712,200716,20293f,202945
mkdir -p $O
args() {
  case $1 in
    story_duel|deck_save|capcom_duel) echo "" ;;
    free_battle_win) echo "--save $O/$1.sav.in --pin-reads $PIN" ;;
    *) echo "--save $O/$1.sav.in" ;;
  esac
}
for s in reload tutorial glossary_options world_map story_duel2 free_battle_win; do cp work/game/cov/deck_save.sav $O/$s.sav.in; done
what=${1:-both}
SCRIPTS="story_duel deck_save reload tutorial capcom_duel free_battle_win glossary_options world_map story_duel2"
if [ "$what" != gamecheck ]; then
  for s in $SCRIPTS; do
    syn=""; [ $s = reload ] && syn=--synthetic
    "$BUILD/cf2-fntest" --rom "$ROM" --input $I/$s.txt $(args $s) $syn --quiet > $O/fn_$s.log 2>&1 &
  done
  wait
fi
if [ "$what" != fntest ]; then
  for s in $SCRIPTS; do
    a=$(args $s | sed 's/--pin-reads [^ ]*//')   # cf2-gamecheck always pins the six reads
    "$BUILD_RECOMP/cf2-gamecheck" --rom "$ROM" --input $I/$s.txt $a --game all --poison --quiet > $O/gc_$s.log 2>&1 &
  done
  wait
fi
[ -x "$BUILD/cf2-game-tests" ] && "$BUILD/cf2-game-tests"
grep -H "RESULT" $O/*.log
grep -H "^dead-store" $O/gc_*.log 2>/dev/null
