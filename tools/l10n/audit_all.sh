#!/bin/sh
# Runs every tests/inputs script on the recompiled game three times with the text audit on
# (cf2-l10n-shot --audit): Japanese with the readable routines, the same-width pseudo-locale
# and the 40%-wider one (tools/l10n/pseudo.py), then summarises with tools/l10n/audit.py:
# writes outside a text area (must be 0), tiles written by the pseudo-locale that the
# Japanese game never writes text to, and the text still drawn in the ROM's glyphs.
#   BUILD=work/build-text-recomp tools/l10n/audit_all.sh [OUT_DIR]
# Needs the pseudo packs (tools/l10n/pseudo.py; pseudo.py --sync) and the saves
# tools/game/run_cov.sh writes (work/game/cov/*.sav).
cd "$(dirname "$0")/../.." || exit 1
ROM=${ROM:-work/cf2.ngc}
[ -f "$ROM" ] || ROM=$(ls rom/*.ngc | head -1)
B=${BUILD:-work/build-text-recomp}/cf2-l10n-shot
O=${1:-work/l10n/audit}
I=tests/inputs
SAVES=work/game/cov
mkdir -p "$O"
run() {  # script lang tag
  s=$1
  save=""
  if [ -f "$SAVES/$s.sav" ] && [ "$s" != deck_save ]; then
    cp "$SAVES/deck_save.sav" "$O/$s.$3.sav"   # the scripts start from the deck_save save
    save="--save $O/$s.$3.sav"
  fi
  if [ "$2" = ja ]; then lang="--game all"; else lang="--lang $2"; fi
  # shellcheck disable=SC2086
  "$B" --rom "$ROM" --input "$I/$s.txt" $lang $save --pin --out "$O/png_$s.$3" --png-every 0 \
    --frames "$(sed -n 's/^# end: frame \([0-9]*\).*/\1/p' "$I/$s.txt" | head -1)" \
    --audit "$O/$s.$3.json" > "$O/$s.$3.log" 2>&1
}
for s in story_duel deck_save capcom_duel reload tutorial glossary_options world_map story_duel2 free_battle_win; do
  run $s ja ja &
  run $s work/l10n/pseudo-sync.json sync &
  run $s work/l10n/pseudo.json stress &
  wait
done
python3 tools/l10n/audit.py "$O"
