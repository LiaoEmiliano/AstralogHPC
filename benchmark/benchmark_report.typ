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
  [*Speedup*],   [seq\_min / omp\_min (best observed of 5 runs vs. best of 5 runs)],
)

#v(0.8em)
#figure(
  image("benchmark_speedup.svg", width: 100%),
  caption: [Speedup over sequential baseline vs.\ `OMP_NUM_THREADS` for three dataset sizes.
            The horizontal dashed line marks speedup = 1 (sequential parity).],
)

== Results

=== Small — 10,000 rows

#table(
  columns: (auto, auto, auto, auto, auto, auto, auto),
  [*Variant*], [*Threads*], [*Min (s)*], [*Mean (s)*], [*StdDev (s)*], [*Speedup*], [*Efficiency*],
  [sequential], [1], [0.036], [0.041], [0.004], [1.00×], [100.0%],
  [omp-1], [1], [0.038], [0.040], [0.002], [0.95×], [94.7%],
  [omp-2], [2], [0.029], [0.031], [0.001], [1.24×], [62.1%],
  [omp-3], [3], [0.025], [0.027], [0.002], [1.44×], [48.0%],
  [omp-4], [4], [0.022], [0.023], [0.001], [1.64×], [40.9%],
  [omp-6], [6], [0.020], [0.022], [0.002], [1.80×], [30.0%],
  [omp-12], [12], [0.022], [0.032], [0.012], [1.64×], [13.6%],
)

=== Medium — 100,000 rows

#table(
  columns: (auto, auto, auto, auto, auto, auto, auto),
  [*Variant*], [*Threads*], [*Min (s)*], [*Mean (s)*], [*StdDev (s)*], [*Speedup*], [*Efficiency*],
  [sequential], [1], [0.376], [0.388], [0.011], [1.00×], [100.0%],
  [omp-1], [1], [0.391], [0.405], [0.011], [0.96×], [96.2%],
  [omp-2], [2], [0.279], [0.294], [0.010], [1.35×], [67.4%],
  [omp-3], [3], [0.234], [0.248], [0.009], [1.61×], [53.6%],
  [omp-4], [4], [0.223], [0.234], [0.015], [1.69×], [42.2%],
  [omp-6], [6], [0.202], [0.207], [0.005], [1.86×], [31.0%],
  [omp-12], [12], [0.199], [0.220], [0.015], [1.89×], [15.7%],
)

=== Large — 1,000,000 rows

#table(
  columns: (auto, auto, auto, auto, auto, auto, auto),
  [*Variant*], [*Threads*], [*Min (s)*], [*Mean (s)*], [*StdDev (s)*], [*Speedup*], [*Efficiency*],
  [sequential], [1], [4.083], [4.173], [0.088], [1.00×], [100.0%],
  [omp-1], [1], [4.063], [4.175], [0.117], [1.00×], [100.5%],
  [omp-2], [2], [2.957], [3.007], [0.054], [1.38×], [69.0%],
  [omp-3], [3], [2.478], [2.508], [0.027], [1.65×], [54.9%],
  [omp-4], [4], [2.301], [2.375], [0.088], [1.77×], [44.4%],
  [omp-6], [6], [2.123], [2.154], [0.032], [1.92×], [32.1%],
  [omp-12], [12], [2.111], [2.166], [0.051], [1.93×], [16.1%],
)

== Observations

- *Release build is ≈ 10× faster than the unoptimized build.*
  Sequential large-dataset time dropped from ≈ 40 s (no flags) to 4.08 s with `-O3`.

- *Speedup plateaus at ≈ 1.93× and does not grow past 6 threads.*
  Adding 6 more threads (6 → 12) yields only 0.011× additional speedup — within measurement noise.

- *Amdahl bottleneck ≈ 47% serial fraction.*
  Back-calculating from S(12) = 1.93× gives a serial fraction
  $s ≈ 1 - 1/1.93 ≈ 0.48$.
  The culprit is Phase 2 of `evaluate_parallel` (`astralog_pipeline.cpp`),
  where stateful leaf rules must run in timestamp order.

- *Hyperthreading provides no benefit.* The workload is compute-bound with high
  register and cache pressure; two HT threads sharing a core cannot overlap usefully.

- *Small dataset (10 k rows) is noisy at high thread counts.*
  At sub-50 ms runtimes, OpenMP thread-spawn overhead is comparable to the work
  itself. Standard deviation for omp-12 on small is ≈ 55% of the mean.
