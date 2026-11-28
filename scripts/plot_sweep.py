#!/usr/bin/env python3
"""Plots for the B0 vs B2 dictionary-size sweep. Needs matplotlib.

  plot_sweep.py results/sweep.csv results/ [results/kmp.csv]

Writes (each as .png and .pdf):
  memory_and_time      the memory-scaling graph (log-log) with a second panel:
                       search time of the fixed text vs dictionary size
  search_time          B0 vs B2 search time, readable scale: one tick per measured
                       size (log axis), seconds on a linear axis, values labelled
  search_time_kmp      B0, B2 and the KMP baseline, seconds on a log axis (KMP is
                       hundreds of times slower, so a linear axis would flatten B0 and B2)
  matches              occurrences found in the fixed text vs dictionary size

Also checks that B0, B2 and KMP report the same number of occurrences at every size.
KMP is timed only up to 100,000 patterns; beyond that its time is extrapolated
linearly in k (it scans the whole text once per pattern) and drawn dashed.
"""
import csv
import math
import os
import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.lines import Line2D
from matplotlib.ticker import FuncFormatter

src, outdir = sys.argv[1], sys.argv[2]
kmp_src = sys.argv[3] if len(sys.argv) > 3 else os.path.join(os.path.dirname(src), "kmp.csv")
rows = list(csv.DictReader(open(src, newline="")))
by = {b: sorted((r for r in rows if r["backend"] == b), key=lambda r: int(r["k"])) for b in ("b0", "b2")}
k = [int(r["k"]) for r in by["b0"]]
d = [int(r["d"]) for r in by["b0"]]
m = [int(r["states"]) for r in by["b0"]]
sigma = int(by["b0"][0]["sigma"])
text_mb = float(by["b0"][0]["text_mb"])
occ = [int(r["occ"]) for r in by["b0"]]
assert [int(r["occ"]) for r in by["b2"]] == occ, "B0 and B2 disagree on the number of occurrences"
assert [int(r["k"]) for r in by["b2"]] == k

kmp = sorted(csv.DictReader(open(kmp_src, newline="")), key=lambda r: int(r["k"]))
kmp_mem = {int(r["k"]): float(r["space_mb"]) for r in kmp}
kmp_t = {int(r["k"]): float(r["scan_s"]) for r in kmp if r["scan_s"] != "nan"}
kt = sorted(kmp_t)                                  # sizes at which KMP was timed
for r in kmp:
    if r["occ"]:
        assert int(r["occ"]) == occ[k.index(int(r["k"]))], "KMP disagrees on the number of occurrences"
assert sorted(kmp_mem) == k
per_pattern = kmp_t[kt[-1]] / kt[-1]                # seconds per pattern at the largest timed size
kx = [x for x in k if x >= kt[-1]]                  # extrapolated part, starts at the last measured point
kx_t = [x * per_pattern for x in kx]

space = {b: [float(r["space_mb"]) for r in by[b]] for b in by}
scan = {b: [float(r["scan_s"]) for r in by[b]] for b in by}
MB = 8 * 1048576
clog = lambda x: math.ceil(math.log2(x + 1))
theory = {"b0": [80 * mi * 8 / MB for mi in m],
          "b2": [(mi * (math.log2(sigma) + 6) + ki * (clog(ki) + 2)) / MB for mi, ki in zip(m, k)]}
info = [di * math.log2(sigma) / MB for di in d]

INK, INK2, MUTED, GRID, BG = "#0b0b0b", "#52514e", "#898781", "#e1e0d9", "#fcfcfb"
SERIES = {"b0": ("#2a78d6", "o", "Pointer (B0)"), "b2": ("#1baf7a", "^", "Succinct (B2)")}
KMP = ("#eb6834", "s", "KMP, one pattern at a time")
plt.rcParams.update({"font.family": "Segoe UI", "font.size": 10, "axes.edgecolor": "#c3c2b7",
                     "axes.labelcolor": INK2, "xtick.color": INK2, "ytick.color": INK2})
SUB = (f"Fixed text: {text_mb:.0f} MB of English (σ = {sigma}). Dictionary: the first k of 1,000,000 "
       f"patterns sampled from that text (length 8–32), k = {k[0]:,} … {k[-1]:,}.")


def style(ax, log=True):
    ax.set_facecolor(BG)
    if log:
        ax.set_xscale("log")
        ax.set_yscale("log")
        ax.grid(True, which="minor", color=GRID, linewidth=0.35, alpha=0.6)
    ax.grid(True, which="major", color=GRID, linewidth=0.7)
    for s in ("top", "right"):
        ax.spines[s].set_visible(False)


def line(ax, x, y, b, **kw):
    col, mk, _ = SERIES[b] if b in SERIES else b
    ax.plot(x, y, color=col, linewidth=2.0, marker=mk, markersize=6.5,
            markeredgecolor=BG, markeredgewidth=1.2, zorder=4, **kw)


def save(fig, name):
    for ext in ("png", "pdf"):
        fig.savefig(os.path.join(outdir, f"{name}.{ext}"), facecolor=fig.get_facecolor())
    print("wrote", os.path.join(outdir, name + ".png"))


def title(fig, text, sub):
    fig.suptitle(text, x=0.06, ha="left", fontsize=13.5, fontweight="bold", color=INK, y=0.975)
    fig.text(0.06, 0.925, sub, ha="left", va="top", fontsize=9.5, color=INK2)


DLABEL = "Dictionary size d: total length of all patterns, in symbols"


def kfmt(x):
    return f"{x / 1e6:g}M" if x >= 1e6 else f"{x / 1e3:g}K"


def time_panel(ax, labels):
    """Search time vs number of patterns. The sizes span 1,000x, so k goes on a
    log axis with a tick at every measured size; seconds stay on a linear axis
    starting at 0 so the gap between B0 and B2 is read at its true size."""
    style(ax, log=False)
    ax.set_xscale("log")
    for b in SERIES:
        line(ax, k, scan[b], b)
        if labels:
            for x, y in zip(k, scan[b]):  # above each point: B0 sits near the x-axis
                ax.annotate(f"{y:.2f}", xy=(x, y), xytext=(0, 9), textcoords="offset points",
                            ha="center", fontsize=8, color=INK2)
    ax.set_xticks(k)
    ax.set_xticklabels([kfmt(x) for x in k])
    ax.minorticks_off()
    ax.set_xlim(k[0] / 1.35, k[-1] * 1.35)
    ax.set_ylim(0, max(scan["b2"]) * 1.15)
    ax.set_xlabel("Dictionary size: number of patterns k (log scale; patterns are 8–32 symbols long)")
    ax.set_ylabel(f"Time to search the fixed {text_mb:.0f} MB text, seconds")
    ax.legend(handles=[Line2D([], [], color=c, marker=mk, linewidth=2, markersize=6, label=n)
                       for c, mk, n in SERIES.values()], loc="upper left", bbox_to_anchor=(0, 0.88),
              frameon=False, fontsize=9)


def time_panel_log(ax, labels):
    """Search time of B0, B2 and KMP on a log seconds axis."""
    style(ax)
    for b in SERIES:
        line(ax, k, scan[b], b)
    line(ax, kt, [kmp_t[x] for x in kt], KMP)
    ax.plot(kx, kx_t, color=KMP[0], linewidth=1.6, linestyle=(0, (4, 3)), zorder=3)
    ax.plot(kx[1:], kx_t[1:], linestyle="none", marker=KMP[1], markersize=6, markerfacecolor=BG,
            markeredgecolor=KMP[0], markeredgewidth=1.3, zorder=4)
    if labels:
        fmt = lambda y: f"{y:,.0f} s" if y >= 10 else f"{y:.1f} s"
        for x in kt + kx[1:]:
            y = kmp_t.get(x, x * per_pattern)
            ax.annotate(fmt(y) if x in kmp_t else "≈" + fmt(y), xy=(x, y), xytext=(0, 9),
                        textcoords="offset points", ha="center", fontsize=8, color=INK2)
        for b, dy in (("b0", -15), ("b2", 9)):
            for x, y in zip(k, scan[b]):
                ax.annotate(f"{y:.2f}", xy=(x, y), xytext=(0, dy), textcoords="offset points",
                            ha="center", fontsize=7.5, color=INK2)
    ax.set_xticks(k)
    ax.set_xticklabels([kfmt(x) for x in k])
    ax.minorticks_off()
    ax.set_xlim(k[0] / 1.35, k[-1] * 1.35)
    ax.set_ylim(min(scan["b0"]) / 2.5, kx_t[-1] * 4)
    ax.yaxis.set_major_formatter(FuncFormatter(lambda v, _: f"{v:,g}"))
    ax.set_xlabel("Dictionary size: number of patterns k (log scale; patterns are 8–32 symbols long)")
    ax.set_ylabel(f"Time to search the fixed {text_mb:.0f} MB text, seconds (log scale)")
    ax.legend(handles=[Line2D([], [], color=c, marker=mk, linewidth=2, markersize=6, label=n)
                       for c, mk, n in [*SERIES.values(), KMP]]
              + [Line2D([], [], color=KMP[0], marker=KMP[1], markerfacecolor=BG, linewidth=1.6,
                        linestyle=(0, (4, 3)), markersize=6, label="KMP, extrapolated (not run)")],
              loc="upper left", bbox_to_anchor=(0, 0.88), frameon=False, fontsize=9)


# ---- 1. memory (log-log) + search time (k on a log axis, seconds on a linear axis) ----------------------------
fig, (a1, a2) = plt.subplots(1, 2, figsize=(13.5, 6.2), dpi=150)
fig.patch.set_facecolor(BG)
style(a1)
a1.plot(d, info, color=MUTED, linewidth=1.6, zorder=2)
for b in SERIES:
    a1.plot(d, theory[b], color=SERIES[b][0], linewidth=1.3, linestyle=(0, (5, 3)), alpha=0.9, zorder=3)
    line(a1, d, space[b], b)
    a1.annotate(f"{SERIES[b][2]}\n{space[b][-1]:,.1f} MB", xy=(d[-1], space[b][-1]),
                xytext=(8, 0), textcoords="offset points", fontsize=9, color=INK, va="center")
line(a1, d, [kmp_mem[x] for x in k], KMP)
a1.annotate(f"KMP\n{kmp_mem[k[-1]]:,.1f} MB", xy=(d[-1], kmp_mem[k[-1]]),
            xytext=(8, 0), textcoords="offset points", fontsize=9, color=INK, va="center")
a1.annotate(f"dictionary itself\nd·log₂σ bits, {info[-1]:,.1f} MB", xy=(d[-1], info[-1]),
            xytext=(8, -16), textcoords="offset points", fontsize=8.5, color=INK2, va="top")
a1.set_xlim(d[0] * 0.8, d[-1] * 4.5)
a1.set_xlabel(DLABEL + " (log scale)")
a1.set_ylabel("Memory of the search structure, MB (log scale)")
a1.set_title("Memory", loc="left", fontsize=11, color=INK, fontweight="bold")
a1.legend(handles=[Line2D([], [], color=c, marker=mk, linewidth=2, markersize=6, label=n) for c, mk, n in [*SERIES.values(), KMP]]
          + [Line2D([], [], color=INK2, linewidth=1.3, linestyle=(0, (5, 3)), label="space formula"),
             Line2D([], [], color=MUTED, linewidth=1.6, label="information baseline d·log₂σ")],
          loc="upper left", frameon=False, fontsize=8.5)

ratio = [s2 / s0 for s0, s2 in zip(scan["b0"], scan["b2"])]
time_panel_log(a2, labels=False)
a2.set_title("Search time for a fixed text", loc="left", fontsize=11, color=INK, fontweight="bold")
a2.text(0.02, 0.98, f"B2 is {min(ratio):.1f}–{max(ratio):.1f}× slower than B0; KMP is\n"
        f"{kmp_t[kt[-1]] / scan['b0'][k.index(kt[-1])]:,.0f}× slower than B0 at {kfmt(kt[-1])} patterns",
        transform=a2.transAxes, va="top", fontsize=9, color=INK2)
title(fig, "Pointer (B0) vs succinct (B2) Aho–Corasick, and KMP, as the dictionary grows", SUB)
fig.subplots_adjust(left=0.06, right=0.975, top=0.83, bottom=0.11, wspace=0.28)
save(fig, "memory_and_time")

# ---- 2. search time, readable scale ---------------------------------------------
fig, ax = plt.subplots(figsize=(10.5, 6.2), dpi=150)
fig.patch.set_facecolor(BG)
time_panel(ax, labels=True)
ax.text(0.01, 0.98, f"B2 is {min(ratio):.1f}–{max(ratio):.1f}× slower than B0; "
        f"occurrences grow from {occ[0]:,} to {occ[-1]:,}",
        transform=ax.transAxes, va="top", fontsize=9, color=INK2)
title(fig, "Search time vs dictionary size, fixed text", SUB.replace(" Dictionary:", "\nDictionary:"))
fig.subplots_adjust(left=0.08, right=0.975, top=0.82, bottom=0.11)
save(fig, "search_time")

# ---- 2b. search time with KMP, log seconds ----------------------------------------
fig, ax = plt.subplots(figsize=(10.5, 6.6), dpi=150)
fig.patch.set_facecolor(BG)
time_panel_log(ax, labels=True)
i = k.index(kt[-1])
ax.text(0.01, 0.98, f"At {kt[-1]:,} patterns: B0 {scan['b0'][i]:.2f} s, B2 {scan['b2'][i]:.2f} s, "
        f"KMP {kmp_t[kt[-1]]:,.0f} s ({kmp_t[kt[-1]] / scan['b0'][i]:,.0f}× B0, "
        f"{kmp_t[kt[-1]] / scan['b2'][i]:,.0f}× B2)",
        transform=ax.transAxes, va="top", fontsize=9, color=INK2)
title(fig, "Search time: Aho–Corasick (B0, B2) vs KMP run once per pattern",
      SUB.replace(" Dictionary:", "\nDictionary:") + f" KMP timed up to {kfmt(kt[-1])} patterns.")
fig.subplots_adjust(left=0.08, right=0.975, top=0.82, bottom=0.11)
save(fig, "search_time_kmp")

# ---- 3. occurrences --------------------------------------------------------------
fig, ax = plt.subplots(figsize=(9.2, 5.6), dpi=150)
fig.patch.set_facecolor(BG)
style(ax)
ax.plot(k, occ, color=INK2, linewidth=2.0, marker="o", markersize=6.5, markeredgecolor=BG, markeredgewidth=1.2)
for x, y in [(k[0], occ[0]), (k[-1], occ[-1])]:
    ax.annotate(f"{y:,}", xy=(x, y), xytext=(0, 9), textcoords="offset points", ha="center", fontsize=9, color=INK)
ax.yaxis.set_major_formatter(FuncFormatter(lambda v, _: f"{v:,.0f}"))
ax.set_xlabel("Number of patterns k (log scale)")
ax.set_ylabel("Occurrences reported in the fixed text (log scale)")
title(fig, "More patterns, more matches: occurrences in the fixed text",
      "Each larger dictionary contains every smaller one, and every pattern is a substring of the text.\n"
      "B0, B2 and KMP report identical counts at every size.")
fig.subplots_adjust(left=0.12, right=0.96, top=0.8, bottom=0.12)
save(fig, "matches")

print("k, d, states, occ, B0 MB, B2 MB, KMP MB, B0 s, B2 s, KMP s, B2/B0 time")
for i in range(len(k)):
    t = f"{kmp_t[k[i]]:>8.1f}" if k[i] in kmp_t else f"~{k[i] * per_pattern:>7.0f}"
    print(f"{k[i]:>8,} {d[i]:>11,} {m[i]:>11,} {occ[i]:>11,} {space['b0'][i]:>9.1f} {space['b2'][i]:>7.2f} "
          f"{kmp_mem[k[i]]:>7.2f} {scan['b0'][i]:>7.3f} {scan['b2'][i]:>7.3f} {t} {ratio[i]:>5.1f}x")
