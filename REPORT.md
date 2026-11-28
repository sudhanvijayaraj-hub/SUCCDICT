# Pointer (B0) vs succinct (B2) Aho–Corasick, with a KMP baseline: how the code works

## 1. The problem

**Dictionary matching:** given k patterns (total length d, alphabet size σ)
and a text T, report every place where a pattern occurs in T. Aho–Corasick
solves this in one left-to-right pass over T. It builds an automaton with
m ≤ d + 1 states, one per distinct prefix of a pattern, with three functions:

| Function | Meaning |
|---|---|
| `go(u, c)` | the state for label(u)·c, if that string is a prefix of some pattern |
| `fail(u)` | the state for the longest proper suffix of label(u) that is a state |
| `report(u)` | the nearest state on u's failure chain where a pattern ends (an output link) |

A textbook implementation stores these as explicit pointers: Θ(m) machine
words, about 640 bits per state here. That is 20–40× the size of the
dictionary itself. B2 stores the *same* three functions in about
m(log σ + 6) bits and answers them with rank/select queries on bitvectors.

## 2. The pipeline, file by file

```
patterns ──► Dictionary ──► Alphabet ──► ranked keys ──► Backend (B0 or B2)
                                                              │
text ─────────────────────────────────────────────► scan() ──┴──► matches
```

**`dictionary.hpp`** removes duplicate and empty patterns, so every pattern
the automaton sees ends at its own state. It keeps a map from these keys back
to the caller's pattern ids, and each pattern's length (bit-packed), so a
match can report its start position.

**`alphabet.hpp`** maps raw bytes to dense ranks 1..σ, where σ counts only
symbols that occur in the patterns. Rank 0 means "in no pattern". The search
loop resets to the root on such a symbol without touching the automaton.

**`automaton.hpp`** defines what a backend must provide (`root`, `go`,
`fail`, `is_terminal`, `key`, `report`, `num_states`, `space_bytes`) and the
one search loop that every backend shares:

```cpp
for each text symbol c (as a rank):
    if c == 0:              u = root; continue
    while go(u, c) == npos and u != root:   u = fail(u)
    if go(u, c) != npos:    u = go(u, c)
    for x = (terminal(u) ? u : report(u)); x != npos; x = report(x):
        output (position, key(x))
```

Backends are template parameters (`Matcher<PointerAC>`,
`Matcher<SuccinctAC<>>`), not virtual classes. The two automata run through
identical search code, so any speed difference comes from the data structure.

### B0: `pointer.hpp`

1. **Trie.** Insert every key, using a hash map from (state, symbol) to the
   child state. Then renumber the states in BFS order, so a state's parent
   always has a smaller id.
2. **Edges.** Each node keeps a vector of `(symbol, target)` edges sorted by
   symbol. `go` scans the edges linearly when there are 8 or fewer and uses
   binary search otherwise.
3. **Failure and output links.** These are built in one pass over the BFS
   order. For the edge u –c→ v, follow u's failure chain until some state
   has a c-edge: its target is `fail(v)`. Then `report(v)` is `fail(v)` if a
   pattern ends at `fail(v)`, otherwise `report(fail(v))`.

Each node holds an edge vector, fail, report, parent, key, depth and its
in-symbol, plus 16 bytes per edge. That is a flat 80 bytes = **640 bits per
state**, which the benchmark measures exactly.

### The bridge: co-lex numbering (`colex.hpp`)

B2 does not store edges explicitly. Its trick is to renumber the states in
**co-lexicographic order**: sort states by their labels read *backwards*.
Three properties follow, and each succinct component rests on one of them.

- **P1: failure tree = preorder.** fail(u) is the longest suffix of label(u)
  that is a state. Read backwards, that is the longest *prefix* of the
  reversed label. So the failure tree is a trie of reversed labels, and
  sorting by reversed label lists it in preorder. A tree stored in preorder
  can be written as **balanced parentheses**: 2 bits per state.
- **P2: last-symbol blocks.** The reversed label starts with the label's last
  symbol, so all states whose label ends in c form one contiguous block
  starting at `C[c]`.
- **P3: goto keeps the order.** If u < v, then u·c < v·c in co-lex order. So
  the c-children appear in the same order as their parents, and
  `go(u, c) = C[c] + (number of c-edges leaving states before u)`
  `       = C[c] + rank_c(L, position of u's edges)`,
  where L lists every state's out-edge symbols in state order. This is the
  LF-mapping step of the FM-index / XBW transform.

`colex_ranks` computes the order by prefix doubling over parent pointers
(⌈log₂ depth⌉ + 1 sorting rounds). `make_colex_layout` writes the automaton
out as plain arrays in the new numbering. `verify_colex_layout` checks P1–P3
and that fail/report/key match B0; the tests run it on random tries.

### B2: `succinct.hpp`

| Part | Structure | Size | Query |
|---|---|---|---|
| goto | **L**: Huffman-shaped wavelet tree over the edge symbols | ≈ m·H₀(L) bits | `rank_c(L, i)` |
| | **B**: unary degrees, `1 0^deg(0) 1 0^deg(1) …`, with select | ≈ 2m bits | finds the slice of L for state u |
| | **C**: the first state of each last-symbol block | σ log m bits | |
| fail | **BP**: failure tree as balanced parentheses (by P1) | ≈ 2m bits | `fail(u) = rank(enclose(select(u+1))) − 1` |
| output | **T**: terminal bitvector + rank/select | ≈ m bits | `is_terminal`, and the k-th terminal |
| | **R**: "u has a terminal proper suffix" filter | m bits | answers most `report` calls in one bit |
| | **BP2**: the report tree, i.e. BP restricted to terminal states | ≈ 2k bits | nearest enclosing terminal pair |
| keys | key id of each terminal state | k log k bits | |

`go(u, c)`: one `select` on B gives u's slice [s, e) of L. If the slice has
6 or fewer edges, walk it with `inverse_select` (symbol and rank in one
wavelet-tree descent). Otherwise compare `rank_c(L, s)` with
`rank_c(L, e)`. An edge exists exactly when they differ, and its target is
`C[c] + rank_c(L, s)`.

**Total:** m(H₀(L) + ~6) + O(k log k) bits. That comes to **14.6–18.8 bits per
state** here, 34–44× smaller than B0.

B2 is built *from* B0: build the pointer automaton, compute the co-lex
layout, compress it, and free the rest. So its peak memory during
construction is the same as B0's. Only the finished automaton is small.

### Baseline: KMP once per pattern (`kmp.hpp`)

To show what a shared automaton buys, `KmpSet` runs Knuth–Morris–Pratt for
each pattern on its own. It stores the patterns back to back (1 byte per
symbol), one 32-bit failure entry per symbol (the longest proper border of
each prefix) and one 32-bit offset per pattern: 5d + 4(k + 1) bytes, about
41.7 bits per pattern symbol. Searching scans the whole text once **per
pattern**, so it costs O(k·n + occ) time instead of O(n + occ). It goes
through the same `ac_bench` program (`--backend kmp`).

## 3. Showing that the implementation works

`tests/ac_tests.cpp` runs on every build (`scripts/build.sh`):

1. The textbook example {he, she, his, hers} in "ushers".
2. 13 edge cases: empty dictionary or text, only empty patterns, nested
   patterns (a, aa, aaa…), duplicates, long output chains, symbols outside
   the alphabet, bytes ≥ 0x80, NUL.
3. 1,200 random dictionaries (σ = 2, 4, 26, 200) with matches planted in the
   text. B0, B2 and KMP must return *exactly* the occurrence list of an
   O(n·d) brute-force matcher, and in presence mode exactly its set of
   patterns.
4. Co-lex properties P1, P2 and P3 on 200 random tries.
5. A space sanity check: B2 is more than 10× smaller than B0.

```
ok  classic example {he, she, his, hers} in "ushers"
ok  13 edge cases
ok  1200 random dictionaries vs brute force (sigma 2, 4, 26, 200)
ok  co-lex properties P1, P2, P3 on 200 random tries
ok  space on 20,000 random patterns: B0 26770 KB, B2 618 KB (43.3x smaller)
all tests passed
```

At full scale, the sweep below checks that B0, B2 and KMP report the same
number of occurrences at every dictionary size (`plot_sweep.py` asserts this). The
demo shows the matches directly:

```
$ ac_match ushers he she his hers
text: "ushers"  (4 patterns, 10 automaton states)
  [1, 3]  she
  [2, 3]  he
  [2, 5]  hers
3 occurrence(s)
B2 agrees with B0: yes
KMP agrees with B0: yes
```

## 4. Experiment: growing the dictionary over a fixed text

**Setup** (`scripts/make_data.py`, `scripts/run_sweep.sh`)

- **Fixed text:** the first 4 MB of the Pizza&Chili `english` corpus. It is
  the same string at every point of the sweep.
- **Dictionary:** 1,000,000 distinct substrings of *that text*, of length
  8–32, in random order. The dictionary of size k is the first k of them,
  for k = 10³, 2·10³, 5·10³, …, 10⁶. Every pattern occurs in the text, and
  every larger dictionary contains every smaller one. So the number of
  matches in the fixed text keeps growing, from 21,355 to 4,181,157.
- Each (k, backend) pair runs in its own process. Search time is the median
  of 3 runs. The machine is WSL2 Ubuntu 24.04 with g++ 13.3 at `-O3 -march=native`.

**Results** (`results/sweep.csv`)

| k | d (symbols) | states m | occurrences | B0 MB | B2 MB | B0 search s | B2 search s | B2 / B0 time |
|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| 1,000 | 18,872 | 16,560 | 21,355 | 1.3 | 0.04 | 0.084 | 0.839 | 10.0× |
| 2,000 | 37,660 | 32,323 | 31,856 | 2.5 | 0.06 | 0.099 | 0.987 | 10.0× |
| 5,000 | 93,558 | 77,165 | 92,361 | 5.9 | 0.15 | 0.128 | 1.107 | 8.6× |
| 10,000 | 186,348 | 148,408 | 212,180 | 11.3 | 0.28 | 0.166 | 1.143 | 6.9× |
| 20,000 | 371,324 | 284,638 | 314,264 | 21.7 | 0.52 | 0.228 | 1.151 | 5.1× |
| 50,000 | 931,638 | 675,383 | 517,912 | 51.5 | 1.19 | 0.370 | 1.198 | 3.2× |
| 100,000 | 1,868,040 | 1,285,571 | 819,289 | 98.1 | 2.25 | 0.539 | 1.306 | 2.4× |
| 200,000 | 3,742,553 | 2,424,073 | 1,333,564 | 184.9 | 4.25 | 0.647 | 1.326 | 2.0× |
| 500,000 | 9,384,989 | 5,469,868 | 2,585,890 | 417.3 | 9.74 | 0.676 | 2.002 | 3.0× |
| 1,000,000 | 18,838,766 | 9,768,500 | 4,181,157 | 745.3 | 17.92 | 0.734 | 2.843 | 3.9× |

B0 and B2 report the same number of occurrences at every size.

**KMP baseline** (`scripts/run_kmp.sh`, `results/kmp.csv`). KMP was timed
(one run each) only up to 100,000 patterns, where one search already takes
almost six minutes. Above that, only its memory was measured, and the time
is extrapolated linearly (≈).

| k | KMP MB | KMP search s | KMP / B0 | KMP / B2 |
|--:|--:|--:|--:|--:|
| 1,000 | 0.09 | 3.1 | 37× | 3.7× |
| 2,000 | 0.19 | 6.5 | 66× | 6.6× |
| 5,000 | 0.47 | 16.1 | 126× | 15× |
| 10,000 | 0.93 | 32.3 | 195× | 28× |
| 20,000 | 1.85 | 68.8 | 302× | 60× |
| 50,000 | 4.63 | 172 | 465× | 144× |
| 100,000 | 9.29 | 341 | 632× | 261× |
| 200,000 | 18.61 | ≈ 681 | ≈ 1,053× | ≈ 514× |
| 500,000 | 46.66 | ≈ 1,704 | ≈ 2,520× | ≈ 851× |
| 1,000,000 | 93.64 | ≈ 3,407 | ≈ 4,642× | ≈ 1,198× |

KMP reports the same occurrence count as B0 and B2 at every timed size.

### Graphs

![Memory and search time](results/memory_and_time.png)

![Search time vs dictionary size](results/search_time.png)

![Search time with the KMP baseline](results/search_time_kmp.png)

The memory panel is log-log: memory spans 10⁻² to 10³ MB, so only log
axes show both automata. The search-time graphs are scaled for reading.
Dictionary size runs from 1,000 to 1,000,000 patterns, so it goes on a log
axis with a tick at each measured size. Time stays on an ordinary axis in
seconds, starting at 0, so the gap between B0 and B2 shows at its true size.
The standalone graph also prints the time at every point. With KMP added,
times span 0.08 s to about an hour, so those graphs use a log time axis;
hollow squares on the dashed line are extrapolated, not measured.

![Occurrences in the fixed text](results/matches.png)

### What they show

- **Memory grows linearly with d for both automata**, and the two lines are
  parallel on the log-log plot. B0 is always 640 bits per state; B2 is
  14.7–18.8. At k = 10⁶, B0 needs **745 MB** and B2 needs **17.9 MB**: 42×
  less, and only 1.24× the 14.4 MB the dictionary itself takes (d·log₂σ
  bits). The dashed space formula, m(log₂σ + 6) + k(⌈log₂k⌉ + 2) bits,
  tracks B2's measured size within a few percent once m is large.
- **Search time grows with the dictionary even though the text is fixed**,
  for two reasons:
  1. *More output.* Occurrences grow almost 200× (21 thousand to 4.2
     million), and each one costs a `report` step.
  2. *Cache misses.* At small k the whole automaton fits in cache. B0
     outgrows the cache first: at 1 MB it searches the text in 0.08 s, and at
     98 MB it takes 0.54 s. After that its time levels off (0.65 → 0.73 s),
     because almost every step is already a cache miss. B2 stays under ~4 MB
     until k = 200,000, so its time barely moves (0.84 → 1.33 s). Beyond
     that its time rises too (2.0 s and 2.8 s), when its 10–18 MB of
     wavelet tree and parentheses leaves the L2/L3 cache and the extra
     matches add `report` work.
- **The speed gap narrows as the dictionary grows:** B2 is 10× slower than
  B0 on small dictionaries, but only 2–4× slower on large ones. B0's
  advantage, one array access per step, mostly disappears once each access
  is a cache miss. B2's rank/select queries cost about the same at every
  size, and its smaller footprint keeps more of it in cache.
- On the search-time graph, B0 climbs from 0.08 s to 0.65 s between 1K and
  200K patterns, then flattens. B2 starts higher, stays almost flat
  (0.84 → 1.33 s) up to 200K patterns, then rises to 2.84 s at 1M.

- **KMP is the opposite trade-off.** Its memory (93.6 MB at 10⁶ patterns)
  is 8× below B0 but 5× above B2. Its search time is one pass over the text
  per pattern, about 3.4 ms each, so it grows linearly with k: 3.1 s at
  1,000 patterns (37× B0) and 341 s at 100,000 (632× B0, 261× B2), heading
  for about an hour at 10⁶. B0 and B2 slow down only 8.7× and 3.4× over the
  whole thousandfold range, because they read the text once.

**Bottom line.** B2 gives 34–44× less memory than B0 and costs 2–4× in
search speed on realistic dictionary sizes. At the largest size it is the
difference between 745 MB and 18 MB. Running KMP once per pattern is both
larger than B2 and hundreds of times slower.

## 5. Four further experiments

Scripts: `scripts/make_lengths.py`, `scripts/run_experiments.sh`,
`scripts/plot_experiments.py`. All three methods run in every experiment, and
`plot_experiments.py` asserts that they agree on the number of occurrences
(or patterns found) everywhere. These runs were made on a later day, when the
machine was about 25% slower (B0 on the 10K dictionary: 0.19–0.21 s here,
0.17 s in Section 4), so compare times within one experiment.

### 5.1 Pattern length grows, number of patterns fixed (`results/lengths.csv`)

k = 10,000 distinct substrings of the 4 MB text, all of length L. The English
text has short lines, so L stops at 64.

| L | states m | occurrences | B0 MB | B2 MB | KMP MB | B0 s | B2 s | KMP s |
|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| 4 | 15,521 | 2,953,880 | 1.2 | 0.06 | 0.23 | 0.141 | 0.979 | 29.6 |
| 6 | 28,752 | 1,055,242 | 2.2 | 0.08 | 0.32 | 0.177 | 1.15 | 33.3 |
| 8 | 44,947 | 341,907 | 3.4 | 0.11 | 0.42 | 0.164 | 1.14 | 40.6 |
| 12 | 83,050 | 68,422 | 6.3 | 0.18 | 0.61 | 0.185 | 1.20 | 36.7 |
| 16 | 122,585 | 38,345 | 9.4 | 0.24 | 0.80 | 0.180 | 1.24 | 36.7 |
| 24 | 202,211 | 25,382 | 15.4 | 0.36 | 1.18 | 0.197 | 1.33 | 36.3 |
| 32 | 281,835 | 20,569 | 21.5 | 0.47 | 1.56 | 0.221 | 1.27 | 36.7 |
| 48 | 441,226 | 16,561 | 33.7 | 0.71 | 2.33 | 0.249 | 1.35 | 36.1 |
| 64 | 599,836 | 12,177 | 45.8 | 0.93 | 3.09 | 0.230 | 1.46 | 32.4 |

![Pattern length](results/pattern_length.png)

Memory follows d = kL for all three; at L = 64, B2 is 13 bits per state and
49× smaller than B0. Occurrences fall 240× while the automaton grows 39×, yet
B0 (0.14 → 0.23 s) and B2 (0.98 → 1.46 s) barely move: their time follows the
automaton's size, not the output. KMP stays at 30–41 s at every length, since
it costs one text pass per pattern however long the pattern is.

### 5.2 Text grows, dictionary fixed (`results/textsize.csv`)

The 10,000-pattern dictionary of Section 4 on the first 1–32 MB of English.

| text MB | occurrences | B0 s | B2 s | KMP s |
|--:|--:|--:|--:|--:|
| 1 | 102,431 | 0.052 | 0.315 | 9.14 |
| 2 | 135,476 | 0.110 | 0.640 | 18.3 |
| 4 | 212,180 | 0.214 | 1.40 | 37.1 |
| 8 | 346,324 | 0.414 | 2.57 | 75.8 |
| 16 | 552,870 | 0.813 | 5.47 | 149 |
| 32 | 1,149,357 | 1.54 | 10.8 | 300 |

![Text size](results/text_size.png)

All three are linear in n: per text symbol B0 costs 46–53 ns, B2 301–335 ns
and KMP 8,700–9,000 ns (about 0.9 ns per symbol per pattern). The ratios do not
change with the text: B2/B0 ≈ 6–7, KMP/B0 ≈ 175–195, KMP/B2 ≈ 26–30.

### 5.3 Number of states vs search time

![States vs time](results/states_vs_time.png)

The measurements of Sections 4 and 5.1, with m on the x-axis. Left, m grows
because k grows (matches grow too); right, because L grows (k fixed, matches
fall). Over the same range of m the automata behave alike in both panels, so
their time is driven by their size (cache footprint) rather than by k or the
number of matches. KMP follows k, not m: rising on the left, flat on the right.

### 5.4 Reporting presence instead of every occurrence (`results/presence.csv`)

`--mode presence` reports which patterns occur. B0/B2 stop walking a report
chain at the first pattern already seen (its chain was walked when it was
first seen), so reporting costs O(k) in total; KMP stops each pattern at its
first match. B0/B2 were run in both modes back to back; KMP "all" is from
`kmp.csv`.

| k | B0 all | B0 presence | B2 all | B2 presence | KMP all | KMP presence |
|--:|--:|--:|--:|--:|--:|--:|
| 1,000 | 0.104 | 0.102 | 1.07 | 0.992 | 3.11 | 1.49 |
| 2,000 | 0.112 | 0.115 | 1.15 | 1.16 | 6.54 | 2.73 |
| 5,000 | 0.150 | 0.151 | 1.23 | 1.22 | 16.1 | 6.68 |
| 10,000 | 0.192 | 0.207 | 1.27 | 1.35 | 32.3 | 13.7 |
| 20,000 | 0.320 | 0.327 | 1.29 | 1.29 | 68.8 | 26.8 |
| 50,000 | 0.587 | 0.543 | 1.28 | 1.31 | 172 | 67.3 |
| 100,000 | 0.709 | 0.759 | 1.38 | 1.36 | 341 | 136 |
| 200,000 | 0.794 | 0.839 | 1.72 | 2.10 | – | – |
| 500,000 | 0.814 | 0.807 | 3.00 | 2.95 | – | – |
| 1,000,000 | 1.19 | 0.920 | 4.81 | 4.66 | – | – |

![Presence](results/presence.png)

For the automata, presence makes no measurable difference (within ±20% noise,
no consistent direction): reporting is cheap next to the transitions, and the
scan cannot stop early because the last pattern first appears late in the text.
KMP gets 2–2.5× faster, but at 100K patterns still needs 136 s against 0.76 s
(B0) and 1.36 s (B2).

## 6. Reproducing

```bash
bash scripts/build.sh
python3 scripts/make_data.py --corpus <first 4 MB of english.50MB> --k 1000000 --out-dir data
bash scripts/run_sweep.sh
bash scripts/run_kmp.sh
python3 scripts/plot_sweep.py results/sweep.csv results/
python3 scripts/make_lengths.py --text data/text.txt --out-dir data/len
bash scripts/run_experiments.sh          # lengths, textsize, presence (about 30 minutes)
python3 scripts/plot_experiments.py results
```
