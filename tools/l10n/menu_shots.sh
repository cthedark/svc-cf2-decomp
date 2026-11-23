#!/bin/sh
# Screenshots of one tests/inputs script at given frames in Japanese (readable code, no
# pack), with the stress pseudo-locale and with the stress pseudo-locale plus a layout
# (default work/l10n/pseudo-menu.json, made by with_layout.py), into OUT/{ja,stress,menu}.
#   BUILD=work/build-menu-recomp tools/l10n/menu_shots.sh SCRIPT OUT JA_FRAMES PACK_FRAMES
# (frames as F,F,...: the pack runs drift from the Japanese one, so they get their own)
cd "$(dirname "$0")/../.." || exit 1
ROM=${ROM:-work/cf2.ngc}
B=${BUILD:-work/build-menu-recomp}/cf2-l10n-shot
s=$1; O=$2; JA=$3; PK=$4
MENU=${MENU_PACK:-work/l10n/pseudo-menu.json}
mkdir -p "$O"
for tag in ja stress menu; do
  case $tag in
    ja) lang="--game all"; at=$JA ;;
    stress) lang="--lang work/l10n/pseudo.json"; at=$PK ;;
    menu) lang="--lang $MENU"; at=$PK ;;
  esac
  save=""
  if [ -f "work/game/cov/$s.sav" ] && [ "$s" != deck_save ]; then
    cp work/game/cov/deck_save.sav "$O/$tag.sav"; save="--save $O/$tag.sav"
  fi
  # shellcheck disable=SC2086
  "$B" --rom "$ROM" --input "tests/inputs/$s.txt" $lang $save --pin --png-at "$at" --out "$O/$tag" > "$O/$tag.log" 2>&1 &
done
wait
