# AstraLog-HPC
### Software Engineering for HPC — A.Y. 2025–2026

AstraLog-HPC is a high-performance spacecraft telemetry rule processor developed as the **Full Track** solution for a simulated Call for Tenders issued by the European Space Agency (ESA). It ingests sensor readings from CSV or JSON-lines files, validates them against a sensor manifest, evaluates a configurable rule set, and emits a nominal CSV and an anomaly log. Two execution modes are provided: a streaming sequential pipeline and an OpenMP-parallelized bulk pipeline that produces bit-identical output.

**Documentation hub & web dashboard:** [AstraLog Control](https://simonereale.github.io/astralog-control/)

---

## Team Members & Effort

| Name Surname | Person Code | Role / Main Focus | Effort (Hours) |
| :--- | :--- | :--- | :--- |
| **Junkai Ji** | 11124508 | Software Architecture & Parallel Implementation | ~80h |
| **Daniela Hu** | 10827749 | G100 Pipeline & Rules implementation | ~50h |
| **Emiliano Liao** | 10889441 | I/O interface & CI/CD & Testing | ~50h |

---

## Repository Structure

```text
.
├── include/                        # Public C++ headers (API surface)
│   ├── astralog.hpp                # PipelineFactory entry point
│   ├── astralog_cli.hpp            # CLI argument parser
│   ├── astralog_config.hpp         # Enums: Priority, RuleType, EvaluationResult
│   ├── astralog_data.hpp           # Measurement, MeasurementBatch, outcome types
│   ├── astralog_input.hpp          # CsvFileSource — CSV → JSON-lines adapter
│   ├── astralog_io.hpp             # CsvSink and LogSink output writers
│   ├── astralog_pipeline.hpp       # JsonValidatorFilter, RuleEvaluationFilter,
│   │                               #   SequentialPipeline, ParallelPipeline
│   ├── astralog_rules.hpp          # Rule hierarchy (Simple, StepDifference,
│   │                               #   Stateful, Correlation)
│   ├── astralog_sensors.hpp        # SensorConfig — YAML manifest loader
│   └── astralog_system_initializer.hpp  # rules.json loader / global rule store
├── src/                            # Implementation files (one per header)
│   ├── main.cpp                    # Entry point for astralog-seq
│   └── main_omp.cpp                # Entry point for astralog-omp
├── tests/
│   ├── cpp/                        # C++ unit tests (Catch2)
│   │   ├── test_rules.cpp
│   │   ├── test_pipeline.cpp
│   │   ├── test_io.cpp
│   │   ├── test_input.cpp
│   │   ├── test_sensors.cpp
│   │   └── test_data.cpp
│   └── test_collector.py           # Python tests for the Phase 1 collector
├── csv_input/                      # ESA-provided input datasets
│   ├── export_sat_alpha_small.csv
│   ├── export_sat_alpha_medium.csv
│   └── export_sat_alpha_large.csv
├── example_data/                   # Reference sensor manifest and rules
│   ├── Current_sensors_sat_alpha.yaml
│   └── Current_rules_sat_alpha.json
├── container/
│   └── astralog.def                # Singularity/Apptainer image definition
├── server/
│   └── astralog_collector.py       # Phase 1 MQTT collector (reference / reuse)
├── benchmark/
│   ├── benchmark.sh                # Quick seq vs omp timing (large dataset only)
│   ├── benchmark_comprehensive.sh  # Full sweep: 3 sizes × 6 thread counts × 5 runs
│   ├── gen_benchmark_report.py     # Reads results CSV → SVG plot + Typst report
│   ├── benchmark_speedup.svg       # Speedup curve (committed, rendered below)
│   ├── benchmark_report.typ        # Typst source for the full report
│   └── benchmark_report.pdf        # Compiled benchmark report
├── CMakeLists.txt
└── Makefile
```

---

## Software Organization & Architecture

### Language and Libraries

| Component | Choice |
| :--- | :--- |
| **Language** | C++23 |
| **JSON parsing** | [`nlohmann/json`](https://github.com/nlohmann/json) |
| **Parallelism** | OpenMP (via `libgomp`) |
| **Build system** | CMake ≥ 3.10 |
| **C++ test framework** | [Catch2](https://github.com/catchorg/Catch2) |
| **Python collector** | `paho-mqtt`, `pytest` |
| **Documentation** | Doxygen (auto-generated into `docs/html/`) |
| **Container** | Singularity / Apptainer |

### Architecture

The library is compiled once as a static archive (`astralog_core`) and linked into two thin executables that differ only in which pipeline variant they instantiate.

```
csv_input / jsonl
        │
        ▼
  CsvFileSource          (astralog_input)
        │  JSON strings
        ▼
  JsonValidatorFilter    (astralog_pipeline)
        │  Measurement objects
        ▼
  BatchPipe              (seq only — groups by timestamp)
        │  MeasurementBatch per timestamp
        ▼
  RuleEvaluationFilter   ──► Rule hierarchy (astralog_rules)
        │  TimestampEvaluationOutcome[]
        ▼
  CsvSink / LogSink      (astralog_io)
        │
        ▼
  valid_data.csv   alarms.log
```

**`SequentialPipeline`** (`astralog-seq`) — streaming, constant memory. Packets are validated one at a time; a `BatchPipe` accumulates them by timestamp and flushes to `RuleEvaluationFilter::evaluate_sequential()` the moment the timestamp changes.

**`ParallelPipeline`** (`astralog-omp`) — bulk, OpenMP-accelerated. All packets are read into memory first, then validated in parallel (`validate_batch`), and rule evaluation runs in three ordered phases: (1) stateless leaf rules in parallel across timestamp groups, (2) stateful leaf rules sequentially in input order to preserve their internal counters, (3) correlation rules and outcome assembly in parallel. The two pipelines produce identical `valid_data.csv` and `alarms.log`.

**Data layout — SoA for SIMD friendliness.** `MeasurementBatch` stores validated readings in a Structure-of-Arrays layout: separate `std::vector<double> values_`, `std::vector<std::string> sensor_ids_`, and `std::vector<std::string> timestamps_` rather than an array of `Measurement` structs. Keeping the numeric `values_` column contiguous gives the compiler the memory access pattern it needs to auto-vectorize the tight comparison loops in rule evaluation, allowing SIMD instructions (SSE/AVX on x86, NEON on ARM) to be emitted without manual intrinsics.

### Rule Types

| Type | JSON key | Behaviour |
| :--- | :--- | :--- |
| `simple` | `"type": "simple"` | Fires when `value op threshold` (stateless, parallel-safe) |
| `step_difference` | `"type": "step_difference"` | Fires when the change from the previous reading `op threshold` (stateful) |
| `stateful` | `"type": "stateful"` | Fires after `consecutive_measurements` consecutive threshold breaches (stateful) |
| `correlation` | `"type": "correlation"` | AND/OR combination of two leaf-rule results across sensors |

### Simplifications and Variations

- The sensor YAML manifest (`--sensors`) is optional; omitting it disables sensor-ID filtering.
- Input is read from CSV files (ESA format); JSON-lines are also accepted directly.
- Output paths default to `valid_data.csv` and `alarms.log` in the working directory.

### Distribution and Parallelization Approach

Rule statefulness is the key constraint. Rules are partitioned at load time into *stateless* (SIMPLE) and *stateful* (STEP\_DIFFERENCE, STATEFUL) buckets. CORRELATION rules depend on leaf results and run last. This three-phase schedule in `evaluate_parallel()` lets all embarrassingly parallel work run under `#pragma omp parallel for` while preserving the sequential contract for stateful rules.

### Usage of AI

We used **Google Gemini** and **Anthropic Claude** throughout the project. Their primary roles were: generating and refining Doxygen-style comments and documentation (ensuring consistency and completeness across all headers), writing boilerplate and cumbersome test cases that would have taken disproportionate time to write by hand, and serving as a fast sounding board when prototyping ideas — letting us try an approach at low cost before committing to it. All generated output was reviewed and adjusted by the team.

---

## Quick Start

### Prerequisites

- CMake ≥ 3.10
- A C++23-capable compiler (GCC 13+ or Clang 16+)
- `nlohmann-json` development headers
- OpenMP runtime (`libgomp` or `libomp`)

On Ubuntu/Debian:
```bash
sudo apt install build-essential cmake nlohmann-json3-dev libgomp1
```

### Build

```bash
# Configure (Release by default) and compile both executables + unit tests
make

# Or explicitly:
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The Makefile exposes four targets:

| Target | Effect |
| :--- | :--- |
| `make` / `make build` | Configure then compile |
| `make configure` | CMake configure only |
| `make test` | Build then run CTest |
| `make clean` | Remove compiled artifacts |

Doxygen HTML documentation is generated into `docs/html/` if Doxygen is found:
```bash
cmake --build build --target docs
```

### Run

Both executables share the same CLI:

```
--input   <file>   Input CSV or JSON-lines file (required)
--rules   <file>   Rule configuration JSON (required)
--sensors <file>   Sensor manifest YAML (optional)
```

**Sequential (streaming, constant memory):**
```bash
./build/astralog-seq \
  --sensors example_data/Current_sensors_sat_alpha.yaml \
  --rules   example_data/Current_rules_sat_alpha.json \
  --input   csv_input/export_sat_alpha_large.csv
```

**OpenMP parallel (bulk, multi-threaded):**
```bash
OMP_NUM_THREADS=4 ./build/astralog-omp \
  --sensors example_data/Current_sensors_sat_alpha.yaml \
  --rules   example_data/Current_rules_sat_alpha.json \
  --input   csv_input/export_sat_alpha_large.csv
```

Both commands write `valid_data.csv` (nominal readings) and `alarms.log` (rule violations) to the current directory.

### Run in a Container (Singularity / Apptainer)

```bash
# Build the image (from repository root)
singularity build --fakeroot astralog.sif container/astralog.def
# or: sudo singularity build astralog.sif container/astralog.def

# Sequential (default runscript)
singularity run --bind $PWD:/work astralog.sif \
  --sensors /work/example_data/Current_sensors_sat_alpha.yaml \
  --rules   /work/example_data/Current_rules_sat_alpha.json \
  --input   /work/csv_input/export_sat_alpha_large.csv

# OpenMP parallel
OMP_NUM_THREADS=4 singularity exec --bind $PWD:/work astralog.sif \
  astralog-omp \
  --sensors /work/example_data/Current_sensors_sat_alpha.yaml \
  --rules   /work/example_data/Current_rules_sat_alpha.json \
  --input   /work/csv_input/export_sat_alpha_large.csv
```

---

## Testing

### C++ Unit Tests

Tests are compiled automatically alongside the main build and run via CTest:

```bash
make test
# or equivalently:
ctest --test-dir build
```

The test suite covers rule evaluation (all four rule types), pipeline correctness (seq vs omp output identity), I/O sinks, CSV input parsing, and sensor manifest loading.

### Python Tests (Phase 1 Collector)

```bash
pip install -r requirements.txt
python3 -m pytest tests/
```

---

## Performance

Benchmarked on an **Intel Core i7-8700K** (6 physical cores / 12 HT threads, 3.70 GHz), Release build (`-O3`), 5 timed runs per configuration with one cache-warm run discarded.

![Speedup vs thread count](benchmark/benchmark_speedup.svg)

Each line is one of the three ESA input datasets. Speedup is relative to `astralog-seq` on the same dataset.

### Results summary — large dataset (1 M rows)

| Variant | Threads | Min (s) | Speedup | Efficiency |
| :--- | ---: | ---: | ---: | ---: |
| sequential | 1 | 4.08 | 1.00× | 100% |
| omp | 2 | 2.96 | 1.38× | 69% |
| omp | 4 | 2.30 | 1.77× | 44% |
| omp | 6 | 2.12 | 1.92× | 32% |
| omp | 12 | 2.11 | 1.93× | 16% |

Speedup plateaus at ≈ 1.93× regardless of thread count. Back-calculating from that ceiling gives a serial fraction of ≈ 47%, which comes from Phase 2 of `evaluate_parallel` where stateful rules must run in timestamp order. Hyperthreading provides no measurable benefit on this compute-bound workload.

> A full report with per-dataset tables, efficiency curves, and methodology notes is available as [`benchmark/benchmark_report.pdf`](benchmark/benchmark_report.pdf).

### Reproducing the benchmark

```bash
# Quick run — seq vs omp on the large dataset only
bash benchmark/benchmark.sh

# Comprehensive sweep — all 3 datasets × 6 thread counts × 5 runs
bash benchmark/benchmark_comprehensive.sh

# Regenerate the SVG plot and Typst report from the results CSV
python3 benchmark/gen_benchmark_report.py
```

### Output identity check

The two pipelines produce bit-identical output. To verify:

```bash
./build/astralog-seq --sensors example_data/Current_sensors_sat_alpha.yaml \
  --rules example_data/Current_rules_sat_alpha.json \
  --input csv_input/export_sat_alpha_large.csv
cp valid_data.csv valid_seq.csv && cp alarms.log alarms_seq.log

OMP_NUM_THREADS=4 ./build/astralog-omp --sensors example_data/Current_sensors_sat_alpha.yaml \
  --rules example_data/Current_rules_sat_alpha.json \
  --input csv_input/export_sat_alpha_large.csv

diff valid_seq.csv valid_data.csv   # should be empty
diff alarms_seq.log alarms.log      # should be empty
```

---

## Pipeline & DevOps Workflow

- **CI:** GitHub Actions runs CMake build, CTest, and Doxygen generation on every push.
- **SLURM:** `job.sh` and `job_omp.sh` submit sequential and OpenMP jobs to a cluster scheduler. Set `OMP_NUM_THREADS` in `job_omp.sh` to control thread count.
- **Container:** `container/astralog.def` builds a self-contained Singularity image that installs all dependencies, compiles both executables, and sets `astralog-seq` as the default runscript.

---

## License

This project is licensed under the **MIT License**. See the `LICENSE` file for details.
