#!/bin/sh
# SPDX-License-Identifier: MIT
# Phase 6a done test (docs/done-test.md): runs tests/inputs scripts on the recompiled game
# with a combined pseudo language (tools/l10n/done_pack.py: made-up text, layout, name entry
# grid, the synthetic picture pack of tools/gfx/pseudo_pack.py) under cf2-l10n-leftover,
# which reports every frame and screen region still showing Japanese.
#
#   BUILD=work/build-done-recomp tools/l10n/done_test.sh MODE [SCRIPT...]
#
# MODE: sync   work/l10n/done-sync.json (same-width text: frame-keyed scripts stay in step);
#              SYNC_PACK=FILE picks another sync pack (the fresh-cart scripts need one
#              without "name_entry": a pack grid changes what the name entry presses type,
#              and the run leaves the Japanese timing there; tools/l10n/done_pack.py --no-names)
#       stress work/l10n/done-stress.json (40% wider text: scripts drift)
#       ja     no language, the readable routines (--game all): checks the detector itself
# SCRIPTs default to every tests/inputs/*.txt. Saves: a "# save: PATH" header line, else the
# deck_save save (work/game/cov/deck_save.sav) for the scripts README.md names, else a fresh
# cart; each run gets its own copy. --pin for every script but the bot recordings.
# Output: work/done/MODE/<script>/ (leftover.json, j_*.png, run.log). Summarise with
# tools/l10n/leftover_report.py work/done/MODE.
# JOBS (default 6) runs in parallel; EVERY (default 1, 4 for scripts over 200,000 frames).
cd "$(dirname "$0")/../.." || exit 1
MODE=${1:?usage: done_test.sh sync|stress|ja [SCRIPT...]}
shift
ROM=${ROM:-work/cf2.ngc}
B=${BUILD:-work/build-done-recomp}/cf2-l10n-leftover
KEYS=${KEYS:-work/done/keys.txt}
O=${OUT:-work/done/$MODE}
JOBS=${JOBS:-6}
case $MODE in
  sync) LANGARG="--lang ${SYNC_PACK:-work/l10n/done-sync.json}" ;;
  stress) LANGARG="--lang work/l10n/done-stress.json" ;;
  ja) LANGARG="--game all" ;;
  *) echo "unknown mode $MODE" >&2; exit 1 ;;
esac
DECK_SAVE_SCRIPTS=" reload tutorial free_battle_win glossary_options world_map story_duel2 name_entry_deck name_entry_deck_latin cards_screens "
[ $# -gt 0 ] || set -- $(ls tests/inputs/*.txt | sed 's|.*/||; s|\.txt$||')
mkdir -p "$O"
run() {
  s=$1
  f=tests/inputs/$s.txt
  d=$O/$s
  mkdir -p "$d"
  end=$(sed -n 's/^# end: frame \([0-9]*\).*/\1/p' "$f" | head -1)
  sv=$(sed -n 's/^# save: *\([^ ]*\).*/\1/p' "$f" | head -1)
  [ -z "$sv" ] && case "$DECK_SAVE_SCRIPTS" in *" $s "*) sv=work/game/cov/deck_save.sav ;; esac
  save=""
  if [ -n "$sv" ]; then cp "$sv" "$d/start.sav"; save="--save $d/start.sav"; fi
  pin="--pin"
  case $s in bot_*) pin="" ;; esac
  every=${EVERY:-1}
  [ -z "$EVERY" ] && [ "${end:-0}" -gt 200000 ] && every=4
  # a PNG at every checkpoint the script names ("# NAME: frame N"), to see where a drifting run is
  marks=$(sed -n 's/^# [^:]*: frame \([0-9]*\).*/\1/p' "$f" | tr '\n' ',')
  # shellcheck disable=SC2086
  "$B" --rom "$ROM" --keys "$KEYS" --input "$f" $LANGARG $save $pin --frames "$end" --every "$every" \
    --max-png 60 ${marks:+--png-at "$marks"} --out "$d" > "$d/run.log" 2>&1
  echo "$s: $(tail -1 "$d/run.log")"
}
for s in "$@"; do
  while [ "$(jobs -r | wc -l)" -ge "$JOBS" ]; do sleep 2; done
  run "$s" &
done
wait
