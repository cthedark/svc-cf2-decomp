#!/bin/sh
# Runs every tests/inputs script on the interpreter with --coverage, writing
# coverage files and the saves later scripts start from into $OUT (default
# work/game/cov/). Then: python3 tools/coverage_diff.py $OUT/*.cov
#   BUILD=work/build-game  ROM=rom/<file>.ngc  OUT=work/game/cov  tools/game/run_cov.sh
# BOT=0 leaves out the bot-recorded scripts (bot_*.txt, fresh cart; they replay
# only under the machine timing they were recorded with, tests/inputs/README.md).
set -e
cd "$(dirname "$0")/../.."
ROM=${ROM:-$(ls rom/*.ngc | head -1)}
B=${BUILD:-work/build-game}/ngpc-run
I=tests/inputs
O=${OUT:-work/game/cov}
PIN=2006e3,2006e7,200712,200716,20293f,202945
mkdir -p $O
for s in story_duel deck_save reload tutorial capcom_duel free_battle_win glossary_options world_map story_duel2; do
  python3 $I/mkscript.py $I/$s.steps $I/$s.txt > /dev/null
done
end() { grep "^# end: frame" $I/$1.txt | tail -1 | awk "{print \$4 + 60}"; }
rm -f $O/deck_save.sav
"$B" --rom "$ROM" --frames $(end story_duel) --input $I/story_duel.txt --coverage $O/story_duel.cov --quiet &
"$B" --rom "$ROM" --frames $(end capcom_duel) --input $I/capcom_duel.txt --coverage $O/capcom_duel.cov --quiet &
if [ "${BOT:-1}" != 0 ]; then
  # A bot script with a "# save: PATH" header starts from a copy of that save
  # (written by an earlier bot script, tests/inputs/README.md).
  for f in $I/bot_*.txt; do
    s=$(basename "$f" .txt)
    sv=$(sed -n 's/^# save: *\([^ ]*\).*/\1/p' "$f" | head -1)
    if [ -n "$sv" ]; then
      cp "$sv" $O/$s.sav
      "$B" --rom "$ROM" --frames $(end $s) --input $f --coverage $O/$s.cov --save $O/$s.sav --quiet &
    else
      "$B" --rom "$ROM" --frames $(end $s) --input $f --coverage $O/$s.cov --quiet &
    fi
  done
fi
"$B" --rom "$ROM" --frames $(end deck_save) --input $I/deck_save.txt --coverage $O/deck_save.cov --save $O/deck_save.sav --quiet
for s in reload tutorial glossary_options world_map story_duel2; do
  cp $O/deck_save.sav $O/$s.sav
  "$B" --rom "$ROM" --frames $(end $s) --input $I/$s.txt --coverage $O/$s.cov --save $O/$s.sav --quiet &
done
cp $O/deck_save.sav $O/free_battle_win.sav
"$B" --rom "$ROM" --frames $(end free_battle_win) --input $I/free_battle_win.txt --coverage $O/free_battle_win.cov \
   --save $O/free_battle_win.sav --pin-reads $PIN --quiet &
wait
ls $O/*.cov
