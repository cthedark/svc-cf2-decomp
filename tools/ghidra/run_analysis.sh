#!/usr/bin/env bash
# Import Card Fighters 2 into a fresh Ghidra project under work/ghidra/, auto-analyse it,
# seed interrupt handlers / code pointers / BIOS calls, and export config/*.txt.
#
# Usage: tools/ghidra/run_analysis.sh [path/to/rom.ngc]
# Env:   GHIDRA_INSTALL_DIR (default ~/tools/ghidra_12.1.4_PUBLIC)
# Needs: the TLCS900H processor module and the Neo Geo Pocket loader installed
#        (see docs/environment.md).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
GHIDRA="${GHIDRA_INSTALL_DIR:-$HOME/tools/ghidra_12.1.4_PUBLIC}"
ROM="${1:-$ROOT/rom/SNK vs. Capcom - Card Fighters 2 - Expand Edition (Japan).ngc}"
EXPECT_SHA1=2c4fc8594f8ba2bf39e62fe8bcb79fc2df5a83b6

sha=$(shasum -a 1 "$ROM" | cut -d' ' -f1)
if [ "$sha" != "$EXPECT_SHA1" ]; then
  echo "ROM SHA-1 $sha does not match $EXPECT_SHA1" >&2
  exit 1
fi

mkdir -p "$ROOT/work/ghidra/logs" "$ROOT/work/ghidra/out"
export CF2_PROJECT_ROOT="$ROOT"

"$GHIDRA/support/analyzeHeadless" "$ROOT/work/ghidra" cf2 \
  -import "$ROM" \
  -loader NeoGeoPocketLoader \
  -overwrite \
  -scriptPath "$ROOT/tools/ghidra" \
  -preScript NgpcPrepare.java \
  -postScript NgpcSeed.java \
  -postScript NgpcExport.java \
  -log "$ROOT/work/ghidra/logs/application.log" \
  > "$ROOT/work/ghidra/logs/headless.log" 2>&1

grep -E 'REPORT|ERROR' "$ROOT/work/ghidra/logs/headless.log" | grep -v 'function body repair' || true
cat "$ROOT/work/ghidra/out/summary.txt"
