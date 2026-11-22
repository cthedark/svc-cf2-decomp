#!/bin/sh
# Runs cf2-l10n-probe over every tests/inputs script, writing work/l10n/probe/<script>.json.
# Needs the saves tools/game/run_cov.sh writes (work/game/cov/deck_save.sav).
#   BUILD=work/build-l10n tools/l10n/probe_all.sh
cd "$(dirname "$0")/../.." || exit 1
ROM=${ROM:-$(ls rom/*.ngc | head -1)}
B=${BUILD:-work/build-l10n}/cf2-l10n-probe
I=tests/inputs
O=work/l10n/probe
SAVE=work/game/cov/deck_save.sav
mkdir -p $O
for s in story_duel deck_save capcom_duel; do
  "$B" --rom "$ROM" --input $I/$s.txt --out $O/$s.json > $O/$s.log 2>&1 &
done
for s in reload tutorial glossary_options world_map story_duel2 free_battle_win; do
  cp "$SAVE" $O/$s.sav.in   # read only by the probe, but keep the original untouched
  "$B" --rom "$ROM" --input $I/$s.txt --save $O/$s.sav.in --out $O/$s.json > $O/$s.log 2>&1 &
done
wait
cat $O/*.log
