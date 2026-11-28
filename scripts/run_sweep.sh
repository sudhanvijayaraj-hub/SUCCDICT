#!/usr/bin/env bash
# Dictionary-size sweep for B0 and B2 over one fixed text.
#
#   scripts/run_sweep.sh [OUT_CSV]          default: results/sweep.csv
#
# Needs data/text.txt and data/patterns.txt (scripts/make_data.py). For each k,
# the dictionary is the first k patterns, so larger dictionaries contain the
# smaller ones and the fixed text has more and more matches.
# Knobs: P2_BUILD (build dir), KS (dictionary sizes), REPEAT (search runs, median).
set -euo pipefail

SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="${P2_BUILD:-$HOME/build/project2}"
KS="${KS:-1000 2000 5000 10000 20000 50000 100000 200000 500000 1000000}"
REPEAT="${REPEAT:-3}"
OUT="${1:-$SRC/results/sweep.csv}"

mkdir -p "$(dirname "$OUT")"
"$BUILD/ac_bench" --header > "$OUT"
for k in $KS; do
  for b in b0 b2; do
    echo "[$(date +%T)] k=$k $b" >&2
    "$BUILD/ac_bench" --backend "$b" --text "$SRC/data/text.txt" --patterns "$SRC/data/patterns.txt" \
        --k "$k" --repeat "$REPEAT" >> "$OUT"
  done
done
echo "wrote $OUT" >&2
