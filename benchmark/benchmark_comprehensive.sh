#!/usr/bin/bash
set -e

cd "$(dirname "$0")/.."

SENSORS=example_data/Current_sensors_sat_alpha.yaml
RULES=example_data/Current_rules_sat_alpha.json
BUILD=build
RUNS=5
RESULTS=benchmark/benchmark_results.csv

# ── 1. Rebuild in Release mode ───────────────────────────────────────────────
echo "=== Rebuilding in Release mode (-O3) ==="
cmake -DCMAKE_BUILD_TYPE=Release -B "$BUILD" -S . > /dev/null 2>&1
cmake --build "$BUILD" --parallel > /dev/null 2>&1
echo "Build complete."
echo ""

# ── 2. Helpers ───────────────────────────────────────────────────────────────
measure() {
    rm -f valid_data.csv alarms.log
    local start end elapsed
    start=$(date +%s%3N)
    "$@" > /dev/null 2>&1
    end=$(date +%s%3N)
    python3 -c "print(f'{($end - $start) / 1000:.3f}')"
}

echo "dataset,variant,threads,run,real_s" > "$RESULTS"

declare -A INPUTS=(
    [small]=csv_input/export_sat_alpha_small.csv
    [medium]=csv_input/export_sat_alpha_medium.csv
    [large]=csv_input/export_sat_alpha_large.csv
)

THREAD_COUNTS=(1 2 3 4 6 12)

# ── 3. Run benchmarks ────────────────────────────────────────────────────────
for dataset in small medium large; do
    INPUT="${INPUTS[$dataset]}"
    echo "========================================"
    echo "Dataset: $dataset  ($INPUT)"
    echo "========================================"

    # Sequential
    printf "  [seq]  warming cache ... "
    measure "$BUILD/astralog-seq" --sensors "$SENSORS" --rules "$RULES" --input "$INPUT"
    echo "done"
    for run in $(seq 1 $RUNS); do
        t=$(measure "$BUILD/astralog-seq" --sensors "$SENSORS" --rules "$RULES" --input "$INPUT")
        echo "$dataset,seq,1,$run,$t" >> "$RESULTS"
        printf "    run %-2s: %ss\n" "$run" "$t"
    done

    # OpenMP — sweep thread counts
    for threads in "${THREAD_COUNTS[@]}"; do
        export OMP_NUM_THREADS=$threads
        printf "  [omp T=%-2s] warming cache ... " "$threads"
        measure "$BUILD/astralog-omp" --sensors "$SENSORS" --rules "$RULES" --input "$INPUT"
        echo "done"
        for run in $(seq 1 $RUNS); do
            t=$(measure "$BUILD/astralog-omp" --sensors "$SENSORS" --rules "$RULES" --input "$INPUT")
            echo "$dataset,omp,$threads,$run,$t" >> "$RESULTS"
            printf "    run %-2s: %ss\n" "$run" "$t"
        done
    done

    echo ""
done

# ── 4. Analysis ──────────────────────────────────────────────────────────────
echo "=== Analysis ==="
python3 - <<'PYEOF'
import csv, statistics
from collections import defaultdict

results = defaultdict(list)
with open("benchmark/benchmark_results.csv") as f:
    for row in csv.DictReader(f):
        key = (row["dataset"], row["variant"], int(row["threads"]))
        results[key].append(float(row["real_s"]))

datasets   = ["small", "medium", "large"]
row_counts = {"small": 10_000, "medium": 100_000, "large": 1_000_000}
threads    = [1, 2, 3, 4, 6, 12]

SEP  = "=" * 78
SEP2 = "-" * 78

print()
print(SEP)
print("  COMPREHENSIVE SPEEDUP REPORT  —  Intel i7-8700K  (6 cores / 12 HT threads)")
print(SEP)

for ds in datasets:
    seq_times = results[(ds, "seq", 1)]
    seq_min   = min(seq_times)
    seq_mean  = statistics.mean(seq_times)
    seq_std   = statistics.stdev(seq_times) if len(seq_times) > 1 else 0.0

    print()
    print(f"  Dataset: {ds:6s}  ({row_counts[ds]:>9,} rows)")
    print(SEP2)
    print(f"  {'Variant':<12} {'Threads':>7} {'Min (s)':>9} {'Mean (s)':>9} {'StdDev':>8} {'Speedup':>9} {'Efficiency':>11}")
    print(SEP2)
    print(f"  {'sequential':<12} {'1':>7} {seq_min:>9.3f} {seq_mean:>9.3f} {seq_std:>8.3f} {'1.00x':>9} {'100.0%':>11}")

    for t in threads:
        times = results[(ds, "omp", t)]
        mn    = min(times)
        mean  = statistics.mean(times)
        std   = statistics.stdev(times) if len(times) > 1 else 0.0
        spdup = seq_min / mn
        eff   = spdup / t * 100.0
        label = f"omp-{t}"
        print(f"  {label:<12} {t:>7} {mn:>9.3f} {mean:>9.3f} {std:>8.3f} {spdup:>8.2f}x {eff:>10.1f}%")
    print()

print(SEP)
print("  Notes:")
print("  · Speedup = seq_min / omp_min  (best-of-N vs best-of-N)")
print("  · Efficiency = Speedup / Threads × 100%")
print("  · 5 runs per configuration, cache warmed before each config")
print("  · Build: Release (-O3 -DNDEBUG)")
print(SEP)
print()
PYEOF

echo "Raw data written to: benchmark_results.csv"
