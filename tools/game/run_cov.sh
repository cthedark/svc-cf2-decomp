#!/bin/sh
# Runs every tests/inputs script on the interpreter with --coverage, writing
# coverage files and the saves later scripts start from into work/game/cov/.
# Then: python3 tools/coverage_diff.py work/game/cov/*.cov
#   BUILD=work/build-game  ROM=rom/<file>.ngc  tools/game/run_cov.sh
set -e
cd "$(dirname "$0")/../.."
ROM=${ROM:-$(ls rom/*.ngc | head -1)}
B=${BUILD:-work/build-game}/ngpc-run
I=tests/inputs
O=work/game/cov
PIN=2006e3,2006e7,200712,200716,20293f,202945
mkdir -p $O
for s in story_duel deck_save reload tutorial capcom_duel free_battle_win glossary_options world_map story_duel2; do
  python3 $I/mkscript.py $I/$s.steps $I/$s.txt > /dev/null
done
end() { grep "^# end: frame" $I/$1.txt | tail -1 | awk "{print \$4 + 60}"; }
rm -f $O/deck_save.sav
"$B" --rom "$ROM" --frames $(end story_duel) --input $I/story_duel.txt --coverage $O/story_duel.cov --quiet &
"$B" --rom "$ROM" --frames $(end capcom_duel) --input $I/capcom_duel.txt --coverage $O/capcom_duel.cov --quiet &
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
