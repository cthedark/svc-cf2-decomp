#!/bin/sh
# SPDX-License-Identifier: MIT
# Bot-driven part of the phase 6a done test (docs/done-test.md): the src/bot story bot plays
# on the recompiled game under cf2-l10n-leftover, with a language (the bot reads RAM, so it
# does not depend on the text's length) or without one (MODE ja, for comparison).
#
#   BUILD=work/build-done-recomp tools/l10n/done_bot.sh MODE NAME FRAMES SPEC [SAVE]
#
# MODE: stress | sync | ja (as tools/l10n/done_test.sh). SPEC: an ngpc-run --bot spec, e.g.
# story:deck=1,save=1,grind=3,freeup=1,seed=7. SAVE: a save to start from (copied).
# Output: work/done/MODE/bot-NAME/ (leftover.json, j_*.png, run.log, bot.log, pads.txt).
cd "$(dirname "$0")/../.." || exit 1
MODE=$1 NAME=$2 FRAMES=$3 SPEC=$4 SAVE=$5
[ -n "$SPEC" ] || { echo "usage: done_bot.sh MODE NAME FRAMES SPEC [SAVE]" >&2; exit 1; }
ROM=${ROM:-work/cf2.ngc}
B=${BUILD:-work/build-done-recomp}/cf2-l10n-leftover
case $MODE in
  sync) LANGARG="--lang work/l10n/done-sync.json" ;;
  stress) LANGARG="--lang work/l10n/done-stress.json" ;;
  ja) LANGARG="--game all" ;;
  *) echo "unknown mode $MODE" >&2; exit 1 ;;
esac
d=${OUT:-work/done/$MODE}/bot-$NAME
mkdir -p "$d"
save=""
if [ -n "$SAVE" ]; then cp "$SAVE" "$d/start.sav"; save="--save $d/start.sav"; fi
# shellcheck disable=SC2086
"$B" --rom "$ROM" --keys "${KEYS:-work/done/keys.txt}" $LANGARG $save --bot "$SPEC" --bot-log "$d/bot.log" \
  --record "$d/pads.txt" --frames "$FRAMES" --every "${EVERY:-1}" --max-png 60 --out "$d" > "$d/run.log" 2>&1
echo "bot-$NAME ($MODE): $(tail -1 "$d/run.log")"
