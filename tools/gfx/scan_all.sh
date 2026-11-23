#!/bin/sh
# Screen samples for the text-graphics inventory (docs/text-graphics.md): runs
# cf2-gfx-scan --scan over the tests/inputs scripts, in parallel, into
# work/gfx/scan/<script>/. Needs work/build-gfx/cf2-gfx-scan and the save that
# tests/inputs/deck_save.txt writes (SAVE=..., default work/game/cov/deck_save.sav,
# from tools/game/run_cov.sh).
#   tools/gfx/scan_all.sh [ROM]
set -e
cd "$(dirname "$0")/../.."
ROM=${1:-$(ls rom/*.ngc | head -n 1)}
BIN=${BIN:-work/build-gfx/cf2-gfx-scan}
SAVE=${SAVE:-work/game/cov/deck_save.sav}
OUT=${OUT:-work/gfx/scan}
mkdir -p "$OUT"
run() {  # name frames [extra args]
	name=$1; frames=$2; shift 2
	"$BIN" --rom "$ROM" --input "tests/inputs/$name.txt" --out "$OUT/$name" --frames "$frames" --scan "$@" \
		> "$OUT/$name.log" 2>&1 &
}
run deck_save 51100
run capcom_duel 6000
run reload 3270 --save "$SAVE"
run tutorial 8950 --save "$SAVE"
run free_battle_win 39950 --save "$SAVE" --pin
run glossary_options 10250 --save "$SAVE"
run world_map 15750 --save "$SAVE"
run story_duel2 41300 --save "$SAVE"
run bot_shop 100000
wait
tail -n 1 "$OUT"/*.log
