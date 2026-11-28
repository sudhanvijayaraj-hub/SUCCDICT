#!/usr/bin/env python3
"""Pattern sets for the pattern-length experiment: the same number of patterns
k at every length, all sampled from the fixed text.

  make_lengths.py --text data/text.txt --k 10000 --lengths 4,6,8,12,16,24,32,48,64 --out-dir data/len

Writes data/len/len_<L>.txt: k distinct substrings of the text, each exactly
L symbols long, one per line, in random order (fixed seed). Every pattern
occurs in the text at least once. The English text has short lines, so 64 is about the longest length with
enough windows free of line breaks. Windows containing '\\n' or '\\r' are skipped.
"""
import argparse
import os
import random


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--text", required=True)
    ap.add_argument("--k", type=int, default=10_000)
    ap.add_argument("--lengths", default="4,6,8,12,16,24,32,48,64")
    ap.add_argument("--seed", type=int, default=2)
    ap.add_argument("--out-dir", required=True)
    a = ap.parse_args()

    text = open(a.text, "rb").read()
    os.makedirs(a.out_dir, exist_ok=True)
    for L in map(int, a.lengths.split(",")):
        rng = random.Random(a.seed * 1000 + L)
        pats, seen, tries = [], set(), 0
        while len(pats) < a.k:
            tries += 1
            if tries > 200 * a.k:
                raise SystemExit(f"length {L}: only {len(pats)} distinct patterns found")
            p = rng.randrange(0, len(text) - L)
            w = text[p:p + L]
            if b"\n" in w or b"\r" in w or w in seen:
                continue
            seen.add(w)
            pats.append(w)
        with open(os.path.join(a.out_dir, f"len_{L}.txt"), "wb") as f:
            f.write(b"\n".join(pats) + b"\n")
        print(f"length {L:>4}: {len(pats):,} patterns")


if __name__ == "__main__":
    main()
