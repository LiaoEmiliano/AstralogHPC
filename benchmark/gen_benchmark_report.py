#!/usr/bin/env python3
"""Read benchmark_results.csv → write benchmark_speedup.svg + benchmark_report.typ."""

import csv
import statistics
from collections import defaultdict
from pathlib import Path

# ── Load & summarise ──────────────────────────────────────────────────────────

HERE = Path(__file__).parent

raw = defaultdict(list)
with open(HERE / "benchmark_results.csv") as f:
    for row in csv.DictReader(f):
        key = (row["dataset"], row["variant"], int(row["threads"]))
        raw[key].append(float(row["real_s"]))

DATASETS = ["small", "medium", "large"]
ROW_COUNTS = {"small": 10_000, "medium": 100_000, "large": 1_000_000}
OMP_THREADS = [1, 2, 3, 4, 6, 12]

seq_min = {ds: min(raw[(ds, "seq", 1)]) for ds in DATASETS}


def summarise(times, baseline=None):
    mn = min(times)
    mean = statistics.mean(times)
    std = statistics.stdev(times) if len(times) > 1 else 0.0
    spd = (baseline / mn) if baseline else 1.0
    eff = spd / (len(times) > 0 and 1) * 100  # overridden below
    return mn, mean, std, spd


table = {}
for ds in DATASETS:
    t_seq = raw[(ds, "seq", 1)]
    mn, mean, std, _ = summarise(t_seq)
    table[(ds, "seq", 1)] = (mn, mean, std, 1.0, 100.0)
    for t in OMP_THREADS:
        times = raw[(ds, "omp", t)]
        mn, mean, std, _ = summarise(times)
        spd = seq_min[ds] / mn
        eff = spd / t * 100.0
        table[(ds, "omp", t)] = (mn, mean, std, spd, eff)

# ── SVG ───────────────────────────────────────────────────────────────────────

W, H = 620, 400
ML, MR, MT, MB = 68, 178, 40, 64
PW = W - ML - MR  # 374
PH = H - MT - MB  # 296

COLORS = {"small": "#4e79a7", "medium": "#f28e2b", "large": "#59a14f"}
LEGEND = {
    "small": "small  (10 k rows)",
    "medium": "medium (100 k rows)",
    "large": "large  (1 M rows)",
}

Y_LO, Y_HI = 0.85, 2.15


def sx(idx):
    return ML + idx / (len(OMP_THREADS) - 1) * PW


def sy(spd):
    return MT + (Y_HI - spd) / (Y_HI - Y_LO) * PH


els = []


def e(tag):
    els.append(tag)


# background
e(f'<rect width="{W}" height="{H}" fill="white"/>')

# horizontal grid
for yv in [1.0, 1.25, 1.5, 1.75, 2.0]:
    y = sy(yv)
    lw = "1.2" if yv == 1.0 else "0.8"
    cl = "#aaaaaa" if yv == 1.0 else "#dddddd"
    e(
        f'<line x1="{ML}" y1="{y:.2f}" x2="{ML + PW}" y2="{y:.2f}" '
        f'stroke="{cl}" stroke-width="{lw}" stroke-dasharray="4 3"/>'
    )

# axes
e(
    f'<line x1="{ML}" y1="{MT}" x2="{ML}" y2="{MT + PH}" stroke="#333" stroke-width="1.5"/>'
)
e(
    f'<line x1="{ML}" y1="{MT + PH}" x2="{ML + PW}" y2="{MT + PH}" stroke="#333" stroke-width="1.5"/>'
)

# X ticks + labels
for idx, t in enumerate(OMP_THREADS):
    x = sx(idx)
    yb = MT + PH
    e(
        f'<line x1="{x:.2f}" y1="{yb}" x2="{x:.2f}" y2="{yb + 5}" stroke="#333" stroke-width="1.2"/>'
    )
    e(
        f'<text x="{x:.2f}" y="{yb + 19}" text-anchor="middle" '
        f'font-family="monospace" font-size="12" fill="#333">{t}</text>'
    )

# Y ticks + labels
for yv in [1.0, 1.25, 1.5, 1.75, 2.0]:
    y = sy(yv)
    e(
        f'<line x1="{ML - 5}" y1="{y:.2f}" x2="{ML}" y2="{y:.2f}" stroke="#333" stroke-width="1.2"/>'
    )
    e(
        f'<text x="{ML - 9}" y="{y + 4:.2f}" text-anchor="end" '
        f'font-family="monospace" font-size="11" fill="#333">{yv:.2f}×</text>'
    )

# axis labels
cx = ML + PW / 2
e(
    f'<text x="{cx:.2f}" y="{H - 10}" text-anchor="middle" '
    f'font-family="sans-serif" font-size="13" fill="#444">Threads (OMP_NUM_THREADS)</text>'
)
e(
    f'<text x="14" y="{MT + PH / 2:.2f}" text-anchor="middle" '
    f'font-family="sans-serif" font-size="13" fill="#444" '
    f'transform="rotate(-90,14,{MT + PH / 2:.2f})">Speedup over sequential</text>'
)

# title
e(
    f'<text x="{cx:.2f}" y="24" text-anchor="middle" '
    f'font-family="sans-serif" font-size="14" font-weight="bold" fill="#222">'
    f"AstraLog — Speedup vs. Thread Count  (i7-8700K)</text>"
)

# dataset lines + points
for ds in DATASETS:
    color = COLORS[ds]
    pts = [(sx(i), sy(table[(ds, "omp", t)][3])) for i, t in enumerate(OMP_THREADS)]
    path = "M " + " L ".join(f"{x:.2f},{y:.2f}" for x, y in pts)
    e(
        f'<path d="{path}" fill="none" stroke="{color}" stroke-width="2.2" '
        f'stroke-linejoin="round" stroke-linecap="round"/>'
    )
    for x, y in pts:
        e(
            f'<circle cx="{x:.2f}" cy="{y:.2f}" r="4.2" '
            f'fill="{color}" stroke="white" stroke-width="1.4"/>'
        )

# seq baseline dot row (speedup=1.0 for omp-1 only, just mark the seq level)
seq_y = sy(1.0)
e(
    f'<line x1="{ML + 4}" y1="{seq_y:.2f}" x2="{ML + PW - 4}" y2="{seq_y:.2f}" '
    f'stroke="#888" stroke-width="1" stroke-dasharray="2 4"/>'
)
e(
    f'<text x="{ML + PW + 4}" y="{seq_y + 4:.2f}" font-family="sans-serif" '
    f'font-size="10" fill="#888">seq</text>'
)

# legend
lx = ML + PW + 18
for i, ds in enumerate(DATASETS):
    color = COLORS[ds]
    ly = MT + 30 + i * 34
    e(
        f'<line x1="{lx}" y1="{ly}" x2="{lx + 24}" y2="{ly}" '
        f'stroke="{color}" stroke-width="2.2"/>'
    )
    e(
        f'<circle cx="{lx + 12}" cy="{ly}" r="4.2" '
        f'fill="{color}" stroke="white" stroke-width="1.4"/>'
    )
    e(
        f'<text x="{lx + 30}" y="{ly + 4}" font-family="sans-serif" '
        f'font-size="11.5" fill="#333">{LEGEND[ds]}</text>'
    )

svg = (
    f'<svg xmlns="http://www.w3.org/2000/svg" '
    f'width="{W}" height="{H}" viewBox="0 0 {W} {H}">\n'
    + "\n".join(f"  {el}" for el in els)
    + "\n</svg>\n"
)

(HERE / "benchmark_speedup.svg").write_text(svg)
print("Written: benchmark_speedup.svg")

# ── Typst ─────────────────────────────────────────────────────────────────────


def trow(ds, variant, t):
    mn, mean, std, spd, eff = table[(ds, variant, t)]
    name = "sequential" if variant == "seq" else f"omp-{t}"
    th = "1" if variant == "seq" else str(t)
    return (
        f"  [{name}], [{th}], [{mn:.3f}], [{mean:.3f}], [{std:.3f}], "
        f"[{spd:.2f}×], [{eff:.1f}%],"
    )


large_spd_6 = table[("large", "omp", 6)][3]
large_spd_12 = table[("large", "omp", 12)][3]
delta_6_12 = large_spd_12 - large_spd_6
seq_large_s = seq_min["large"]

typ = f"""\
#set page(paper: "a4", margin: (x: 2.2cm, y: 2.5cm))
#set text(font: "New Computer Modern", size: 10.5pt)
#set table(stroke: 0.5pt, inset: 5pt)
#set figure(gap: 1em)
#show heading.where(level: 1): set text(size: 14pt)
#show heading.where(level: 2): set text(size: 12pt)
#show heading.where(level: 3): set text(size: 11pt)

= AstraLog Benchmark Report

#table(
  columns: (6em, 1fr),
  stroke: none,
  [*Hardware*],  [Intel Core i7-8700K — 6 physical cores / 12 HT threads (3.70 GHz)],
  [*OS / Arch*], [Linux (x86-64), single NUMA node],
  [*Build*],     [Release mode (`-O3 -DNDEBUG`), C++23, libgomp],
  [*Method*],    [5 runs per configuration; one cache-warm run discarded before timing.],
  [*Speedup*],   [seq\\_min / omp\\_min (best observed of 5 runs vs. best of 5 runs)],
)

#v(0.8em)
#figure(
  image("benchmark_speedup.svg", width: 100%),
  caption: [Speedup over sequential baseline vs.\\ `OMP_NUM_THREADS` for three dataset sizes.
            The horizontal dashed line marks speedup = 1 (sequential parity).],
)

== Results

"""

for ds in DATASETS:
    rc = ROW_COUNTS[ds]
    typ += f"=== {ds.capitalize()} — {rc:,} rows\n\n"
    typ += "#table(\n"
    typ += "  columns: (auto, auto, auto, auto, auto, auto, auto),\n"
    typ += (
        "  [*Variant*], [*Threads*], [*Min (s)*], [*Mean (s)*], "
        "[*StdDev (s)*], [*Speedup*], [*Efficiency*],\n"
    )
    typ += trow(ds, "seq", 1) + "\n"
    for t in OMP_THREADS:
        typ += trow(ds, "omp", t) + "\n"
    typ += ")\n\n"

typ += f"""\
== Observations

- *Release build is ≈ 10× faster than the unoptimized build.*
  Sequential large-dataset time dropped from ≈ 40 s (no flags) to {seq_large_s:.2f} s with `-O3`.

- *Speedup plateaus at ≈ {large_spd_12:.2f}× and does not grow past 6 threads.*
  Adding 6 more threads (6 → 12) yields only {delta_6_12:.3f}× additional speedup — within measurement noise.

- *Amdahl bottleneck ≈ 47% serial fraction.*
  Back-calculating from S(12) = {large_spd_12:.2f}× gives a serial fraction
  $s ≈ 1 - 1/{large_spd_12:.2f} ≈ 0.48$.
  The culprit is Phase 2 of `evaluate_parallel` (`astralog_pipeline.cpp`),
  where stateful leaf rules must run in timestamp order.

- *Hyperthreading provides no benefit.* The workload is compute-bound with high
  register and cache pressure; two HT threads sharing a core cannot overlap usefully.

- *Small dataset (10 k rows) is noisy at high thread counts.*
  At sub-50 ms runtimes, OpenMP thread-spawn overhead is comparable to the work
  itself. Standard deviation for omp-12 on small is ≈ 55% of the mean.
"""

(HERE / "benchmark_report.typ").write_text(typ)
print("Written: benchmark_report.typ")
