#!/bin/sh
# Screenshots of every tests/inputs script in Japanese and with the two pseudo-locales
# (tools/l10n/pseudo.py), every EVERY frames, into OUT/<script>/{ja,sync,stress}/fNNNNNN.png.
# Put runs side by side with tools/l10n/contact.py.
#   BUILD=work/build-text-recomp EVERY=1000 tools/l10n/shots.sh [OUT] [SCRIPT...]
cd "$(dirname "$0")/../.." || exit 1
ROM=${ROM:-work/cf2.ngc}
[ -f "$ROM" ] || ROM=$(ls rom/*.ngc | head -1)
B=${BUILD:-work/build-text-recomp}/cf2-l10n-shot
O=${1:-work/l10n/shots/wave5/runs}
[ $# -gt 0 ] && shift
EVERY=${EVERY:-1000}
I=tests/inputs
SCRIPTS=${*:-"story_duel deck_save capcom_duel reload tutorial glossary_options world_map story_duel2 free_battle_win"}
for s in $SCRIPTS; do
  end=$(sed -n 's/^# end: frame \([0-9]*\).*/\1/p' "$I/$s.txt" | head -1)
  for tag in ja sync stress; do
    case $tag in
      ja) lang="--game all" ;;
      sync) lang="--lang work/l10n/pseudo-sync.json" ;;
      stress) lang="--lang work/l10n/pseudo.json" ;;
    esac
    save=""
    if [ -f "work/game/cov/$s.sav" ] && [ "$s" != deck_save ]; then
      mkdir -p "$O/$s"
      cp work/game/cov/deck_save.sav "$O/$s/$tag.sav"
      save="--save $O/$s/$tag.sav"
    fi
    # shellcheck disable=SC2086
    "$B" --rom "$ROM" --input "$I/$s.txt" $lang $save --pin --frames "$end" --png-every "$EVERY" \
      --out "$O/$s/$tag" > /dev/null 2>&1 &
  done
  wait
done
echo "shots in $O"
