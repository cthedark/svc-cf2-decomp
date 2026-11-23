#!/bin/sh
# Walks the cursor over every menu each tests/inputs script reaches (cf2-menu-walk),
# in Japanese (no pack) and with a language file, into OUT/<script>/{ja,pack}/walk.txt.
#   BUILD=work/build-menu-recomp LANG_FILE=work/l10n/pseudo-menu.json \
#     tools/l10n/menu_walk_all.sh [OUT] [SCRIPT...]
cd "$(dirname "$0")/../.." || exit 1
ROM=${ROM:-work/cf2.ngc}
B=${BUILD:-work/build-menu-recomp}/cf2-menu-walk
O=${1:-work/menu/walk}
[ $# -gt 0 ] && shift
L=${LANG_FILE:-work/l10n/pseudo-menu.json}
I=tests/inputs
SCRIPTS=${*:-"story_duel deck_save capcom_duel reload tutorial glossary_options world_map story_duel2 free_battle_win"}
for s in $SCRIPTS; do
  end=$(sed -n 's/^# end: frame \([0-9]*\).*/\1/p' "$I/$s.txt" | head -1)
  for tag in ja pack; do
    lang=""; [ $tag = pack ] && lang="--lang $L"
    mkdir -p "$O/$s"
    save=""
    if [ -f "work/game/cov/$s.sav" ] && [ "$s" != deck_save ]; then
      cp work/game/cov/deck_save.sav "$O/$s/$tag.sav"; save="--save $O/$s/$tag.sav"
    fi
    # shellcheck disable=SC2086
    "$B" --rom "$ROM" --input "$I/$s.txt" $lang $save --pin --frames "$end" --out "$O/$s/$tag" > "$O/$s/$tag.log" 2>&1 &
  done
  wait
done
grep -h "menus walked" "$O"/*/*.log
