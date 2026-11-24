#!/bin/sh
# Function-level (cf2-fntest) and game-level (cf2-gamecheck --poison) checks of
# every src/game routine over every tests/inputs script (the nine .steps scripts
# and any bot-recorded bot_*.txt), plus the ROM-free cf2-game-tests. Needs the
# save that tools/game/run_cov.sh writes (work/game/cov/deck_save.sav). Logs go to
# $OUT (default work/game/verify/). Known: task.run_list fails a few cf2-fntest
# entries (ROM calls see BIOS/flash state the scratch machine already advanced;
# docs/notes-game.md 2026-11-22).
#   BUILD=work/build-game BUILD_RECOMP=work/build-game-recomp [OUT=DIR] [JOBS=N] \
#     tools/game/verify_all.sh [fntest|gamecheck] [SCRIPT...]
cd "$(dirname "$0")/../.." || exit 1
ROM=${ROM:-$(ls rom/*.ngc | head -1)}
BUILD=${BUILD:-work/build-game}
BUILD_RECOMP=${BUILD_RECOMP:-work/build-game-recomp}
I=tests/inputs
O=${OUT:-work/game/verify}
JOBS=${JOBS:-6}
PIN=2006e3,2006e7,200712,200716,20293f,202945
mkdir -p "$O"
# A bot script with a "# save: PATH" header starts from a copy of that save
# (written by an earlier bot script, tests/inputs/README.md); other bot scripts
# start from a fresh cart.
bot_save() { sed -n 's/^# save: *\([^ ]*\).*/\1/p' "$I/$1.txt" | head -1; }
args() {
  case $1 in
    bot_*) if [ -n "$(bot_save $1)" ]; then echo "--save $O/$1.sav.in"; fi ;;
    story_duel|deck_save|capcom_duel|name_entry_rom) echo "" ;;
    free_battle_win) echo "--save $O/$1.sav.in --pin-reads $PIN" ;;
    *) echo "--save $O/$1.sav.in" ;;
  esac
}
for s in reload tutorial glossary_options world_map story_duel2 free_battle_win name_entry_deck name_entry_cursor cards_screens card_gift; do cp work/game/cov/deck_save.sav "$O/$s.sav.in"; done
for f in $I/bot_*.txt; do
  s=$(basename "$f" .txt); sv=$(bot_save $s)
  [ -n "$sv" ] && cp "$sv" "$O/$s.sav.in"
done
what=${1:-both}
[ $# -gt 0 ] && shift
SCRIPTS="$*"
if [ -z "$SCRIPTS" ]; then
  SCRIPTS="story_duel deck_save reload tutorial capcom_duel free_battle_win glossary_options world_map story_duel2"
  for f in $I/bot_*.txt; do [ -f "$f" ] && SCRIPTS="$SCRIPTS $(basename "$f" .txt)"; done
fi
# runs "$@" in the background, at most $JOBS at a time
n=0
job() { "$@" & n=$((n + 1)); if [ $n -ge "$JOBS" ]; then wait; n=0; fi; }
if [ "$what" != gamecheck ]; then
  for s in $SCRIPTS; do
    syn=""; [ "$s" = reload ] && syn=--synthetic
    job sh -c "\"$BUILD/cf2-fntest\" --rom \"$ROM\" --input $I/$s.txt $(args $s) $syn --quiet > $O/fn_$s.log 2>&1"
  done
  wait; n=0
fi
if [ "$what" != fntest ]; then
  for s in $SCRIPTS; do
    a=$(args $s | sed 's/--pin-reads [^ ]*//')   # cf2-gamecheck always pins the six reads
    job sh -c "\"$BUILD_RECOMP/cf2-gamecheck\" --rom \"$ROM\" --input $I/$s.txt $a --game all --poison --quiet > $O/gc_$s.log 2>&1"
  done
  wait
fi
[ -x "$BUILD/cf2-game-tests" ] && "$BUILD/cf2-game-tests"
grep -H "RESULT" "$O"/*.log
