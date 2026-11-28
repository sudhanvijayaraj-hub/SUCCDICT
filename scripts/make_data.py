#!/usr/bin/env python3
"""Make the fixed search text and one nested pattern list for the scaling sweep.

  make_data.py --corpus english.50MB --text-bytes 4194304 --k 1000000 --out-dir data

Writes
  data/text.txt      the fixed string that is searched (first --text-bytes of the corpus)
  data/patterns.txt  --k distinct patterns, one per line, in random order

Every pattern is a substring of text.txt itself (length --min-len..--max-len),
so every pattern occurs at least once. The dictionary of size k is the first k
lines of patterns.txt, so each larger dictionary contains every smaller one:
the number of occurrences in the fixed text can only grow as k grows.
Windows containing '\\n' or '\\r' are skipped (the pattern file is line based).
"""
import argparse
import os
import random


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--corpus", required=True)
    ap.add_argument("--text-bytes", type=int, default=4 << 20)
    ap.add_argument("--k", type=int, default=1_000_000)
    ap.add_argument("--min-len", type=int, default=8)
    ap.add_argument("--max-len", type=int, default=32)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--out-dir", required=True)
    a = ap.parse_args()

    with open(a.corpus, "rb") as f:
        text = f.read(a.text_bytes)
    rng = random.Random(a.seed)
    pats, seen = [], set()
    tries = 0
    while len(pats) < a.k:
        tries += 1
        if tries > 50 * a.k:
            raise SystemExit(f"could only sample {len(pats)} distinct patterns")
        L = rng.randint(a.min_len, a.max_len)
        p = rng.randrange(0, len(text) - L)
        w = text[p:p + L]
        if b"\n" in w or b"\r" in w or w in seen:
            continue
        seen.add(w)
        pats.append(w)  # sampling order is already random

    os.makedirs(a.out_dir, exist_ok=True)
    with open(os.path.join(a.out_dir, "text.txt"), "wb") as f:
        f.write(text)
    with open(os.path.join(a.out_dir, "patterns.txt"), "wb") as f:
        f.write(b"\n".join(pats) + b"\n")
    print(f"text {len(text):,} bytes, {len(pats):,} patterns, d = {sum(map(len, pats)):,}")


if __name__ == "__main__":
    main()
