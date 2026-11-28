#!/usr/bin/env bash
# KMP baseline over the same fixed text and the same nested dictionaries as
# run_sweep.sh. KMP scans the whole text once per pattern, so its search time
# grows linearly with k; it is timed only up to 100,000 patterns (about 10
# minutes in total). For the larger sizes only the memory is measured.
#
#   scripts/run_kmp.sh [OUT_CSV]          default: results/kmp.csv
#
# Knobs: P2_BUILD (build dir), KS_TIMED, KS_MEMORY, REPEAT (search runs, median).
set -euo pipefail

SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="${P2_BUILD:-$HOME/build/project2}"
KS_TIMED="${KS_TIMED:-1000 2000 5000 10000 20000 50000 100000}"
KS_MEMORY="${KS_MEMORY:-200000 500000 1000000}"
REPEAT="${REPEAT:-1}"
OUT="${1:-$SRC/results/kmp.csv}"

run() {
  echo "[$(date +%T)] kmp k=$1 repeat=$2" >&2
  "$BUILD/ac_bench" --backend kmp --text "$SRC/data/text.txt" --patterns "$SRC/data/patterns.txt" \
      --k "$1" --repeat "$2" >> "$OUT"
}

mkdir -p "$(dirname "$OUT")"
"$BUILD/ac_bench" --header > "$OUT"
for k in $KS_TIMED; do run "$k" "$REPEAT"; done
for k in $KS_MEMORY; do run "$k" 0; done
echo "wrote $OUT" >&2
