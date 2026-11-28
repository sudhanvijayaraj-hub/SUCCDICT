#!/usr/bin/env bash
# The three extra measured experiments (the fourth, states vs time, is drawn
# from sweep.csv and lengths.csv). B0, B2 and KMP in each.
#
#   scripts/run_experiments.sh [lengths|textsize|presence ...]   default: all three
#
#   lengths   k = 10,000 patterns of exact length L = 4 .. 64 over the fixed
#             4 MB text                                     -> results/lengths.csv
#   textsize  the first 10,000 patterns of data/patterns.txt over the first
#             1 .. 32 MB of the English corpus              -> results/textsize.csv
#   presence  report only which patterns occur (not every occurrence), same
#             dictionaries as the main sweep; B0/B2 are also re-run in count
#             mode next to it, for a like-for-like comparison -> results/presence.csv
#
# Needs data/text.txt, data/patterns.txt (make_data.py), data/len/ (make_lengths.py)
# and the corpus file (CORPUS, default ~/sac-data/texts/english.50MB).
# B0/B2 searches are the median of REPEAT runs; KMP is run once (it is slow).
set -euo pipefail

SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="${P2_BUILD:-$HOME/build/project2}"
CORPUS="${CORPUS:-$HOME/sac-data/texts/english.50MB}"
REPEAT="${REPEAT:-3}"
LENGTHS="${LENGTHS:-4 6 8 12 16 24 32 48 64}"
TEXT_MB="${TEXT_MB:-1 2 4 8 16 32}"
KS="${KS:-1000 2000 5000 10000 20000 50000 100000 200000 500000 1000000}"
KS_KMP="${KS_KMP-1000 2000 5000 10000 20000 50000 100000}"
BENCH="$BUILD/ac_bench"

rep() { [[ $1 == kmp ]] && echo 1 || echo "$REPEAT"; }
log() { echo "[$(date +%T)] $*" >&2; }

lengths() {
  local out="$SRC/results/lengths.csv"
  "$BENCH" --header > "$out"
  for L in $LENGTHS; do
    for b in b0 b2 kmp; do
      [[ " ${LEN_BACKENDS:-b0 b2 kmp} " == *" $b "* ]] || continue
      log "lengths L=$L $b"
      "$BENCH" --backend "$b" --text "$SRC/data/text.txt" --patterns "$SRC/data/len/len_$L.txt" \
          --repeat "$(rep $b)" >> "$out"
    done
  done
}

textsize() {
  local out="$SRC/results/textsize.csv"
  "$BENCH" --header > "$out"
  for mb in $TEXT_MB; do
    for b in b0 b2 kmp; do
      log "textsize ${mb}MB $b"
      "$BENCH" --backend "$b" --text "$CORPUS" --max-text $((mb * 1048576)) \
          --patterns "$SRC/data/patterns.txt" --k 10000 --repeat "$(rep $b)" >> "$out"
    done
  done
}

presence() {
  local out="$SRC/results/presence.csv"
  "$BENCH" --header > "$out"
  # B0/B2: both modes back to back in the same run, so they are measured
  # under the same machine conditions.
  for k in $KS; do
    for b in b0 b2; do
      for mode in count presence; do
        log "presence k=$k $b $mode"
        "$BENCH" --backend "$b" --text "$SRC/data/text.txt" --patterns "$SRC/data/patterns.txt" \
            --k "$k" --repeat "$REPEAT" --mode "$mode" >> "$out"
      done
    done
  done
  for k in $KS_KMP; do
    log "presence k=$k kmp"
    "$BENCH" --backend kmp --text "$SRC/data/text.txt" --patterns "$SRC/data/patterns.txt" \
        --k "$k" --repeat 1 --mode presence >> "$out"
  done
}

mkdir -p "$SRC/results"
for e in "${@:-lengths textsize presence}"; do
  for x in $e; do "$x"; done
done
log "done"
