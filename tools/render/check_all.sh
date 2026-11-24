#!/bin/sh
# Runs cf2-hires-check over every tests/inputs script (docs/upscale.md, "Exactness
# test" and "Render model measurements"): each frame (or every EVERY-th) is drawn by
# the hi-res renderer with the nearest filter at scales 1-8 in turn (CHECK=cycle, or
# CHECK=N for one scale) and compared with the native frame scaled, pixel for pixel;
# --stats counts how often the K2GE state changes between lines.
#   BUILD=work/build-hires-recomp  OUT=work/hires/check  JOBS=6  tools/render/check_all.sh
# Saves are only read: scripts that start from the deck_save save use
# work/game/cov/deck_save.sav (tools/game/run_cov.sh writes it); bot scripts with a
# "# save: PATH" header use that save (tests/inputs/README.md).
cd "$(dirname "$0")/../.." || exit 1
ROM=${ROM:-$(ls rom/*.ngc | head -1)}
B=${BUILD:-work/build-hires-recomp}/cf2-hires-check
I=tests/inputs
O=${OUT:-work/hires/check}
SAVE=${SAVE:-work/game/cov/deck_save.sav}
CHECK=${CHECK:-cycle}
EVERY=${EVERY:-1}
JOBS=${JOBS:-6}
mkdir -p "$O"
end() { grep "^# end: frame" "$I/$1.txt" | tail -1 | awk '{print $4 + 60}'; }
jobs_file="$O/jobs.txt"
: > "$jobs_file"
add() {  # script name, then extra arguments
  s=$1; shift
  echo "$s --frames $(end $s) $*" >> "$jobs_file"
}
for s in story_duel capcom_duel deck_save name_entry_rom; do add $s; done
add name_entry_latin --lang lang/names-latin.json
add name_entry_hangul --lang lang/names-ko.json
for s in reload tutorial glossary_options world_map story_duel2 cards_screens card_gift name_entry_cursor name_entry_deck; do
  add $s --save "$SAVE"
done
add name_entry_deck_latin --save "$SAVE" --lang lang/names-latin.json
add free_battle_win --save "$SAVE" --pin
for f in $I/bot_*.txt; do
  s=$(basename "$f" .txt)
  sv=$(sed -n 's/^# save: *\([^ ]*\).*/\1/p' "$f" | head -1)
  if [ -n "$sv" ]; then add $s --save "$sv"; else add $s; fi
done
# Longest first so the pool finishes together.
sort -t' ' -k3 -n -r "$jobs_file" -o "$jobs_file"
# One small script per job (BSD xargs -I limits a line to 255 bytes).
mkdir -p "$O/jobs"
n=0
while read -r s args; do
  n=$((n + 1))
  echo "\"$B\" --rom \"$ROM\" --input $I/$s.txt $args --check $CHECK --every $EVERY --stats > $O/$s.log 2>&1" \
    > "$O/jobs/$(printf %03d $n)_$s.sh"
done < "$jobs_file"
ls "$O"/jobs/*.sh | xargs -P "$JOBS" -n 1 sh
for s in $(cut -d' ' -f1 "$jobs_file"); do
  printf '%s: ' "$s"
  grep '^check:' "$O/$s.log" | tail -1 || echo "no result (see $O/$s.log)"
done
