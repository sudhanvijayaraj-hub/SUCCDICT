#!/usr/bin/env python3
"""Graphs for the four extra experiments. Needs matplotlib.

  plot_experiments.py results/

Reads results/{sweep,kmp,lengths,textsize,presence}.csv and writes (.png and .pdf):
  pattern_length   k = 10,000 patterns of length L = 4..64: memory and search time vs L
  text_size        a fixed 10,000-pattern dictionary: search time vs text size (1..32 MB)
  states_vs_time   search time vs number of automaton states m, with m grown two ways:
                   more patterns (main sweep) and longer patterns (length experiment)
  presence         report every occurrence vs report only which patterns occur

Every graph puts B0, B2 and KMP together. Times span four orders of magnitude
(KMP is hundreds of times slower), so time axes are logarithmic and the
measured values are printed next to the points. Also checks that the three
methods agree on the number of occurrences / patterns found everywhere.
"""
import csv
import os
import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.lines import Line2D
from matplotlib.ticker import FuncFormatter

res = sys.argv[1] if len(sys.argv) > 1 else "results"


def load(name):
    return list(csv.DictReader(open(os.path.join(res, name), newline="")))


def by_backend(rows, key):
    out = {}
    for r in rows:
        out.setdefault(r["backend"], []).append(r)
    return {b: sorted(v, key=key) for b, v in out.items()}


INK, INK2, MUTED, GRID, BG = "#0b0b0b", "#52514e", "#898781", "#e1e0d9", "#fcfcfb"
SERIES = {"b0": ("#2a78d6", "o", "Pointer (B0)"), "b2": ("#1baf7a", "^", "Succinct (B2)"),
          "kmp": ("#eb6834", "s", "KMP, one pattern at a time")}
plt.rcParams.update({"font.family": "Segoe UI", "font.size": 10, "axes.edgecolor": "#c3c2b7",
                     "axes.labelcolor": INK2, "xtick.color": INK2, "ytick.color": INK2})


def style(ax, logx=True, logy=True):
    ax.set_facecolor(BG)
    if logx:
        ax.set_xscale("log")
    if logy:
        ax.set_yscale("log")
    ax.grid(True, which="major", color=GRID, linewidth=0.7)
    for s in ("top", "right"):
        ax.spines[s].set_visible(False)


def line(ax, x, y, b, hollow=False, dashed=False, **kw):
    col, mk, _ = SERIES[b]
    ax.plot(x, y, color=col, linewidth=1.6 if dashed else 2.0, marker=mk, markersize=6.5,
            linestyle=(0, (4, 3)) if dashed else "-", markeredgecolor=col if hollow else BG,
            markerfacecolor=BG if hollow else col, markeredgewidth=1.3, zorder=4, **kw)


def labels(ax, x, y, dy=9, fmt=None, size=7.5):
    fmt = fmt or tfmt
    for xi, yi in zip(x, y):
        ax.annotate(fmt(yi), xy=(xi, yi), xytext=(0, dy), textcoords="offset points",
                    ha="center", fontsize=size, color=INK2)


def tfmt(y):
    return f"{y:,.0f}" if y >= 10 else (f"{y:.1f}" if y >= 1 else f"{y:.2f}")


def legend(ax, extra=(), **kw):
    h = [Line2D([], [], color=c, marker=mk, linewidth=2, markersize=6, label=n) for c, mk, n in SERIES.values()]
    ax.legend(handles=h + list(extra), frameon=False, fontsize=8.5, **kw)


def secfmt(ax):
    ax.yaxis.set_major_formatter(FuncFormatter(lambda v, _: f"{v:,g}"))


def title(fig, text, sub, y_sub=0.925):
    fig.suptitle(text, x=0.06, ha="left", fontsize=13.5, fontweight="bold", color=INK, y=0.975)
    fig.text(0.06, y_sub, sub, ha="left", va="top", fontsize=9.5, color=INK2)


def save(fig, name):
    for ext in ("png", "pdf"):
        fig.savefig(os.path.join(res, f"{name}.{ext}"), facecolor=fig.get_facecolor())
    print("wrote", os.path.join(res, name + ".png"))


def kfmt(x):
    return f"{x / 1e6:g}M" if x >= 1e6 else f"{x / 1e3:g}K"


def ticks(ax, xs, fmt=str):
    ax.set_xticks(xs)
    ax.set_xticklabels([fmt(x) for x in xs])
    ax.minorticks_off()


f = lambda r, c: float(r[c])

# ================= 1. pattern length =========================================
L_rows = by_backend(load("lengths.csv"), lambda r: int(r["d"]))
Ls = [round(int(r["d"]) / int(r["k"])) for r in L_rows["b0"]]
kL = int(L_rows["b0"][0]["k"])
occL = [int(r["occ"]) for r in L_rows["b0"]]
for b in ("b2", "kmp"):
    assert [int(r["occ"]) for r in L_rows[b]] == occL, f"{b} disagrees in lengths.csv"
mL = [int(r["states"]) for r in L_rows["b0"]]

fig, (a1, a2) = plt.subplots(1, 2, figsize=(13.5, 6.2), dpi=150)
fig.patch.set_facecolor(BG)
style(a1, logx=True, logy=True)
for b in SERIES:
    y = [f(r, "space_mb") for r in L_rows[b]]
    line(a1, Ls, y, b)
    a1.annotate(f"{y[-1]:,.1f} MB", xy=(Ls[-1], y[-1]), xytext=(7, 0), textcoords="offset points",
                fontsize=8.5, color=INK, va="center")
ticks(a1, Ls)
a1.set_xlim(Ls[0] / 1.2, Ls[-1] * 1.6)
secfmt(a1)
a1.set_xlabel("Pattern length L, symbols (log scale)")
a1.set_ylabel("Memory, MB (log scale)")
a1.set_title("Memory", loc="left", fontsize=11, color=INK, fontweight="bold")
legend(a1, loc="upper left")

style(a2, logx=True, logy=True)
for b in SERIES:
    y = [f(r, "scan_s") for r in L_rows[b]]
    line(a2, Ls, y, b)
    labels(a2, Ls, y, dy=-15 if b == "b0" else 9)
ticks(a2, Ls)
a2.set_xlim(Ls[0] / 1.2, Ls[-1] * 1.2)
lo = min(f(r, "scan_s") for r in L_rows["b0"])
a2.set_ylim(lo / 3, max(f(r, "scan_s") for r in L_rows["kmp"]) * 4)
secfmt(a2)
a2.set_xlabel("Pattern length L, symbols (log scale)")
a2.set_ylabel("Time to search the fixed 4 MB text, seconds (log scale)")
a2.set_title("Search time", loc="left", fontsize=11, color=INK, fontweight="bold")
a2.text(0.02, 0.98, f"Occurrences fall from {occL[0]:,} (L = {Ls[0]}) to {occL[-1]:,} (L = {Ls[-1]});\n"
        f"automaton states grow from {mL[0]:,} to {mL[-1]:,}",
        transform=a2.transAxes, va="top", fontsize=9, color=INK2)
legend(a2, loc="upper left", bbox_to_anchor=(0, 0.74))
title(fig, f"Longer patterns, same number of patterns (k = {kL:,})",
      f"Fixed text: 4 MB of English. For each length L, {kL:,} distinct substrings of the text of exactly that "
      f"length. B0, B2 and KMP report identical occurrence counts at every L.")
fig.subplots_adjust(left=0.06, right=0.975, top=0.83, bottom=0.11, wspace=0.25)
save(fig, "pattern_length")

# ================= 2. text size ==============================================
T_rows = by_backend(load("textsize.csv"), lambda r: f(r, "text_mb"))
mbs = [f(r, "text_mb") for r in T_rows["b0"]]
occT = [int(r["occ"]) for r in T_rows["b0"]]
for b in ("b2", "kmp"):
    assert [int(r["occ"]) for r in T_rows[b]] == occT, f"{b} disagrees in textsize.csv"
kT = int(T_rows["b0"][0]["k"])

fig, ax = plt.subplots(figsize=(10.5, 6.4), dpi=150)
fig.patch.set_facecolor(BG)
style(ax)
for b in SERIES:
    y = [f(r, "scan_s") for r in T_rows[b]]
    line(ax, mbs, y, b)
    labels(ax, mbs, y, dy=-15 if b == "b0" else 9)
ticks(ax, mbs, lambda x: f"{x:g}")
ax.set_xlim(mbs[0] / 1.3, mbs[-1] * 1.3)
ax.set_ylim(min(f(r, "scan_s") for r in T_rows["b0"]) / 3, max(f(r, "scan_s") for r in T_rows["kmp"]) * 4)
secfmt(ax)
ax.set_xlabel("Text size, MB (log scale; prefixes of the 50 MB English corpus)")
ax.set_ylabel("Search time, seconds (log scale)")
ns = {b: [f(r, "ns_per_char") for r in T_rows[b]] for b in SERIES}
ax.text(0.01, 0.98, "Per text symbol: " + ", ".join(
    f"{SERIES[b][2].split(',')[0]} {min(ns[b]):,.0f}–{max(ns[b]):,.0f} ns" for b in SERIES)
        + f";  occurrences grow from {occT[0]:,} to {occT[-1]:,}",
        transform=ax.transAxes, va="top", fontsize=9, color=INK2)
legend(ax, loc="upper left", bbox_to_anchor=(0, 0.92))
title(fig, "Search time vs text size, fixed dictionary",
      f"Dictionary: the same {kT:,} patterns (length 8–32) throughout. Text: the first 1 to {mbs[-1]:g} MB of "
      f"English.\nAll three are linear in the text length; the lines are parallel on the log–log plot.")
fig.subplots_adjust(left=0.08, right=0.975, top=0.82, bottom=0.11)
save(fig, "text_size")

# ================= 3. states vs time =========================================
S = by_backend(load("sweep.csv"), lambda r: int(r["k"]))
K = {int(r["k"]): r for r in load("kmp.csv") if r["scan_s"] != "nan"}
mS = [int(r["states"]) for r in S["b0"]]
kS = [int(r["k"]) for r in S["b0"]]

fig, (a1, a2) = plt.subplots(1, 2, figsize=(13.5, 6.2), dpi=150, sharey=True)
fig.patch.set_facecolor(BG)
for ax, m, rows, kx, ttl in (
        (a1, mS, S, [x for x in kS if x in K], "More patterns (k = 1K … 1M, length 8–32)"),
        (a2, mL, L_rows, None, f"Longer patterns (k = {kL:,}, L = {Ls[0]} … {Ls[-1]})")):
    style(ax)
    for b in ("b0", "b2"):
        y = [f(r, "scan_s") for r in rows[b]]
        line(ax, m, y, b)
    if kx is None:
        line(ax, m, [f(r, "scan_s") for r in rows["kmp"]], "kmp")
    else:
        line(ax, [m[kS.index(x)] for x in kx], [f(K[x], "scan_s") for x in kx], "kmp")
    ax.set_title(ttl, loc="left", fontsize=11, color=INK, fontweight="bold")
    ax.set_xlabel("Number of automaton states m (log scale)")
    ax.xaxis.set_major_formatter(FuncFormatter(lambda v, _: kfmt(v) if v >= 1e3 else f"{v:g}"))
secfmt(a1)
a1.set_ylabel("Time to search the fixed 4 MB text, seconds (log scale)")
legend(a1, loc="upper left")
for ax, rows, m in ((a1, S, mS), (a2, L_rows, mL)):
    for b, dy in (("b0", -15), ("b2", 9)):
        y = [f(r, "scan_s") for r in rows[b]]
        for i in (0, len(m) - 1):
            ax.annotate(f"{y[i]:.2f} s", xy=(m[i], y[i]), xytext=(0, dy), textcoords="offset points",
                        ha="center", fontsize=8, color=INK2)
a2.text(0.02, 0.98, f"Here occurrences fall ({occL[0]:,} → {occL[-1]:,})\nwhile the automaton grows",
        transform=a2.transAxes, va="top", fontsize=9, color=INK2)
a1.text(0.98, 0.02, "KMP: placed at the m of the same dictionary;\nit has no states, it stores one table per pattern",
        transform=a1.transAxes, ha="right", va="bottom", fontsize=8, color=INK2)
title(fig, "Search time vs number of automaton states",
      "The same fixed 4 MB text. Left: states grow because the dictionary has more patterns (and more matches). "
      "Right: states grow\nbecause the patterns are longer, with the number of patterns fixed and fewer matches.",
      y_sub=0.93)
fig.subplots_adjust(left=0.06, right=0.975, top=0.80, bottom=0.11, wspace=0.08)
save(fig, "states_vs_time")

# ================= 4. presence ===============================================
prow = load("presence.csv")
P = by_backend([r for r in prow if r["mode"] == "presence"], lambda r: int(r["k"]))
# B0/B2 in count mode, measured back to back with presence mode in the same run
PC = by_backend([r for r in prow if r["mode"] == "count"], lambda r: int(r["k"]))
for b, rows in P.items():
    for r in rows:
        assert int(r["occ"]) == int(r["k"]), f"{b} presence at k={r['k']} found {r['occ']}"
for b in ("b0", "b2"):
    assert [int(r["occ"]) for r in PC[b]] == [int(r["occ"]) for r in S[b]]
fig, ax = plt.subplots(figsize=(10.5, 6.6), dpi=150)
fig.patch.set_facecolor(BG)
style(ax)
for b in ("b0", "b2"):
    line(ax, kS, [f(r, "scan_s") for r in PC[b]], b)
    yp = [f(r, "scan_s") for r in P[b]]
    line(ax, [int(r["k"]) for r in P[b]], yp, b, hollow=True, dashed=True)
kk = sorted(K)
line(ax, kk, [f(K[x], "scan_s") for x in kk], "kmp")
kp = [int(r["k"]) for r in P["kmp"]]
yk = [f(r, "scan_s") for r in P["kmp"]]
line(ax, kp, yk, "kmp", hollow=True, dashed=True)
labels(ax, kp, yk, dy=-15)
labels(ax, kk, [f(K[x], "scan_s") for x in kk], dy=9)
for b, dy in (("b0", -15), ("b2", 12)):  # B0/B2: label first, middle and last only
    yp = [f(r, "scan_s") for r in P[b]]
    sel = ([0] if b == "b0" else []) + [kS.index(100000), len(kS) - 1]  # B2 at 1K would hit KMP's label
    labels(ax, [kS[i] for i in sel], [yp[i] for i in sel], dy=dy)
ticks(ax, kS, kfmt)
ax.set_xlim(kS[0] / 1.35, kS[-1] * 1.35)
ax.set_ylim(min(f(r, "scan_s") for r in P["b0"]) / 3, max(f(K[x], "scan_s") for x in kk) * 4)
secfmt(ax)
ax.set_xlabel("Dictionary size: number of patterns k (log scale)")
ax.set_ylabel("Time to search the fixed 4 MB text, seconds (log scale)")
legend(ax, loc="upper left", bbox_to_anchor=(0, 0.93),
       extra=[Line2D([], [], color=INK2, linewidth=2, label="every occurrence (solid, filled)"),
              Line2D([], [], color=INK2, linewidth=1.6, linestyle=(0, (4, 3)), marker="o", markerfacecolor=BG,
                     markeredgecolor=INK2, label="presence only (dashed, hollow; labelled)")])
ax.text(0.01, 0.98, "Presence: which patterns occur, not where. All three find all k patterns at every size.",
        transform=ax.transAxes, va="top", fontsize=9, color=INK2)
title(fig, "Reporting presence instead of every occurrence",
      "Fixed text: 4 MB of English; dictionaries as in the main sweep. B0/B2 stop a report chain at a pattern "
      "already seen;\nKMP stops scanning for a pattern at its first match. KMP timed up to "
      f"{kfmt(max(kp))} patterns. B0/B2 modes were run back to back.")
fig.subplots_adjust(left=0.08, right=0.975, top=0.82, bottom=0.11)
save(fig, "presence")

# ================= tables for the write-up =================================
print("\nlengths: L, m, occ, B0 MB, B2 MB, KMP MB, B0 s, B2 s, KMP s")
for i, L in enumerate(Ls):
    r = {b: L_rows[b][i] for b in SERIES}
    print(L, mL[i], occL[i], *(r[b]["space_mb"] for b in SERIES), *(r[b]["scan_s"] for b in SERIES))
print("\ntextsize: MB, occ, B0 s, B2 s, KMP s")
for i, mb in enumerate(mbs):
    print(mb, occT[i], *(T_rows[b][i]["scan_s"] for b in SERIES))
print("\npresence: k, B0 count s, B0 pres s, B2 count s, B2 pres s, KMP count s, KMP pres s")
pk = {b: {int(r["k"]): r for r in P[b]} for b in P}
for i, x in enumerate(kS):
    print(x, PC["b0"][i]["scan_s"], pk["b0"][x]["scan_s"], PC["b2"][i]["scan_s"], pk["b2"][x]["scan_s"],
          K[x]["scan_s"] if x in K else "-", pk["kmp"][x]["scan_s"] if x in pk["kmp"] else "-")
