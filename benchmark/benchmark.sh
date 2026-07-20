#!/usr/bin/bash
set -e

cd "$(dirname "$0")/.."

SENSORS=example_data/Current_sensors_sat_alpha.yaml
RULES=example_data/Current_rules_sat_alpha.json
INPUT=csv_input/export_sat_alpha_large.csv
BUILD=build
LOG=benchmark/benchmark.log
# --------------------------

ARGS="--sensors $SENSORS --rules $RULES --input $INPUT"

run() {
    echo "== $1 ==" | tee -a "$LOG"
    rm -f valid_data.csv alarms.log
    { time $2 $ARGS ; } 2>&1 | tee -a "$LOG"
}

: > "$LOG"
run "sequential" "$BUILD/astralog-seq"
run "openmp"     "$BUILD/astralog-omp"

echo "results written to $LOG"
