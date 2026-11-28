# Project 2: pointer (B0) vs succinct (B2) Aho–Corasick, with a KMP baseline

A smaller copy of the parent `succinct-ac` project. It keeps only the two
automata being compared:

- **B0, pointer:** the textbook Aho–Corasick automaton with explicit edges and links.
- **B2, succinct:** the same automaton stored in about 15 bits per state
  (after Belazzougui, CPM 2010).

As a baseline it also runs **KMP once per pattern** (`kmp.hpp`): no shared
automaton, the text is scanned once for every pattern.

B1 (compact), B3 (hybrid), the structural-string extension, Google Test and
Google Benchmark are all left out. The only dependency is sdsl-lite.

[REPORT.md](REPORT.md) explains how the code works and what the measurements show.

## Layout

```
include/sac/
  sac.hpp         core types (state, pattern, symbol ids)
  alphabet.hpp    raw bytes -> dense ranks 1..σ
  dictionary.hpp  pattern ids, duplicates, lengths
  automaton.hpp   backend interface, the search loop, Matcher<Backend>
  pointer.hpp     B0
  colex.hpp       co-lex state numbering that B2 is built on, plus a P1–P3 checker
  succinct.hpp    B2
  kmp.hpp         baseline: Knuth–Morris–Pratt, one pattern at a time
apps/ac_match.cpp   demo: print the matches of a few patterns (B0, B2 and KMP must agree)
apps/ac_bench.cpp   benchmark one backend (b0, b2, kmp) on one (text, dictionary): one CSV row
tests/ac_tests.cpp  B0, B2 and KMP against brute force, plus the co-lex checks
scripts/
  build.sh        configure, build, run the tests (WSL/Linux)
  make_data.py    fixed text + 1,000,000 nested patterns sampled from it
  run_sweep.sh    the dictionary-size sweep -> results/sweep.csv
  run_kmp.sh      the KMP baseline on the same sizes -> results/kmp.csv
  plot_sweep.py   the dictionary-size graphs in results/
  make_lengths.py pattern sets of one exact length (pattern-length experiment)
  run_experiments.sh  pattern length, text size, presence -> results/*.csv
  plot_experiments.py the graphs for those, plus states vs time
```

## Running it (inside WSL/Linux)

```bash
bash scripts/build.sh                          # build into ~/build/project2 and run the tests
~/build/project2/ac_match ushers he she his hers

# the fixed text is the first 4 MB of the Pizza&Chili english corpus
head -c 4194304 ~/sac-data/texts/english.50MB > /tmp/english4mb
python3 scripts/make_data.py --corpus /tmp/english4mb --k 1000000 --out-dir data
bash scripts/run_sweep.sh                      # results/sweep.csv (about 10 minutes)
bash scripts/run_kmp.sh                        # results/kmp.csv (about 10 minutes)
python3 scripts/plot_sweep.py results/sweep.csv results/
python3 scripts/make_lengths.py --text data/text.txt --out-dir data/len
bash scripts/run_experiments.sh                # lengths, textsize, presence (about 30 minutes)
python3 scripts/plot_experiments.py results
```

`data/` is not committed: `make_data.py` recreates it exactly (fixed seed).
