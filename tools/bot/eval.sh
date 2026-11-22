#!/bin/sh
# Evaluates the duel bot over many deals: from SAVE, runs the story bot until its
# first duel ends, one run per seed in parallel, and prints each run's duel result.
# Different seeds move presses to other frames, so the game deals different cards.
#   tools/bot/eval.sh SAVE FRAMES OUTDIR SEED...      e.g. ... work/game/cov/deck_save.sav 60000 work/bot/ev 1 2 3 4
# Environment: BUILD (default work/build-bot), ROM (default rom/*.ngc), BOT_OPTS (extra
# options appended to the bot spec, e.g. ",freeduels=1").
set -u
save=$1; frames=$2; out=$3; shift 3
cd "$(dirname "$0")/../.."
B=${BUILD:-work/build-bot}/ngpc-run
ROM=${ROM:-$(ls rom/*.ngc | head -1)}
mkdir -p "$out"
for s in "$@"; do
  cp "$save" "$out/s$s.sav"
  "$B" --rom "$ROM" --frames "$frames" --save "$out/s$s.sav" \
       --bot "story:seed=$s,maxduels=1,verbose=2${BOT_OPTS:-}" \
       --bot-log "$out/s$s.log" > "$out/s$s.out" 2>&1 &
done
wait
for s in "$@"; do
  printf "seed %s: " "$s"; grep "duel" "$out/s$s.out" | tail -1
done
