#!/bin/sh
# Gate of the hi-res text layer (docs/upscale.md, "Hi-res text"): draw records must not
# change the game. Runs each script with a language pack twice, draw records on and off,
# and compares the per-frame hashes of work RAM, VRAM and the frame (cf2-hires-text-shot
# --hash-out). Prints "same" or the first differing frame per run.
#   BUILD=work/build-htext-recomp tools/l10n/hires_text_gate.sh [OUT] [PACK...]
cd "$(dirname "$0")/../.." || exit 1
ROM=${ROM:-work/cf2.ngc}
B=${BUILD:-work/build-htext-recomp}/cf2-hires-text-shot
O=${1:-work/htext/gate}
[ $# -gt 0 ] && shift
PACKS=${*:-"lang/sample-ko.json lang/sample-en.json work/htext/pseudo.json"}
mkdir -p "$O"
fail=0
for s in story_duel deck_save; do
  end=$(sed -n 's/^# end: frame \([0-9]*\).*/\1/p' "tests/inputs/$s.txt" | head -1)
  for p in $PACKS; do
    tag=$s.$(basename "$p" .json)
    "$B" --rom "$ROM" --input "tests/inputs/$s.txt" --lang "$p" --pin --frames "$end" --hash-out "$O/$tag.on" > "$O/$tag.on.log" 2>&1 &
    "$B" --rom "$ROM" --input "tests/inputs/$s.txt" --lang "$p" --pin --frames "$end" --no-records --hash-out "$O/$tag.off" > "$O/$tag.off.log" 2>&1 &
  done
  wait
  for p in $PACKS; do
    tag=$s.$(basename "$p" .json)
    n=$(wc -l < "$O/$tag.on")
    if cmp -s "$O/$tag.on" "$O/$tag.off" && [ "$n" -eq "$end" ]; then
      printf "%-28s same (%s frames; %s)\n" "$tag" "$n" "$(tail -1 "$O/$tag.on.log")"
    else
      printf "%-28s DIFFERENT: %s\n" "$tag" "$(cmp "$O/$tag.on" "$O/$tag.off" 2>&1 | head -1) (frames $n of $end)"
      fail=1
    fi
  done
done
exit $fail
