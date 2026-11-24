#!/bin/sh
# Runs cf2-l10n-probe over every tests/inputs script, writing work/l10n/probe/<script>.json.
# Needs the saves tools/game/run_cov.sh writes (work/game/cov/deck_save.sav).
#   BUILD=work/build-l10n tools/l10n/probe_all.sh
# The bot-recorded scripts (tests/inputs/bot_*.txt) are probed too (BOT=0 leaves them
# out). Each starts from a fresh cart unless its header has a line
# "# save: work/bot/NAME.sav": then the probe starts from a copy of that save. They replay
# only under the machine timing they were recorded with (tests/inputs/README.md).
cd "$(dirname "$0")/../.." || exit 1
ROM=${ROM:-$(ls rom/*.ngc | head -1)}
B=${BUILD:-work/build-l10n}/cf2-l10n-probe
I=tests/inputs
O=${OUT:-work/l10n/probe}   # OUT=DIR writes the probe files elsewhere
SAVE=work/game/cov/deck_save.sav
mkdir -p $O
for s in story_duel deck_save capcom_duel; do
  "$B" --rom "$ROM" --input $I/$s.txt --out $O/$s.json > $O/$s.log 2>&1 &
done
for s in reload tutorial glossary_options world_map story_duel2 free_battle_win deck_work_lit; do
  cp "$SAVE" $O/$s.sav.in   # read only by the probe, but keep the original untouched
  "$B" --rom "$ROM" --input $I/$s.txt --save $O/$s.sav.in --out $O/$s.json > $O/$s.log 2>&1 &
done
if [ "${BOT:-1}" != 0 ]; then
  for f in $I/bot_*.txt; do
    [ -f "$f" ] || continue
    s=$(basename "$f" .txt)
    sv=$(sed -n 's/^# save: *\([^ ]*\).*/\1/p' "$f" | head -1)
    if [ -n "$sv" ]; then
      cp "$sv" $O/$s.sav.in
      "$B" --rom "$ROM" --input "$f" --save $O/$s.sav.in --out $O/$s.json > $O/$s.log 2>&1 &
    else
      "$B" --rom "$ROM" --input "$f" --out $O/$s.json > $O/$s.log 2>&1 &
    fi
  done
fi
wait
cat $O/*.log
