#!/usr/bin/env bash
# Shared G100 container execution logic (sourced from job.sh / job_omp.sh).
set -euo pipefail

WORKDIR="${SLURM_SUBMIT_DIR:-$PWD}"
cd "$WORKDIR"

SIF="${ASTRALOG_SIF:-${WORKDIR}/astralog.sif}"
SENSORS="${ASTRALOG_SENSORS:-${WORKDIR}/example_data/Current_sensors_sat_alpha.yaml}"
RULES="${ASTRALOG_RULES:-${WORKDIR}/example_data/Current_rules_sat_alpha.json}"
INPUT="${ASTRALOG_INPUT:-${WORKDIR}/csv_input/export_sat_alpha_small.csv}"
BIN="${ASTRALOG_BIN:-astralog-seq}"
OMP_THREADS="${OMP_NUM_THREADS:-${SLURM_CPUS_PER_TASK:-4}}"
export OMP_NUM_THREADS="${OMP_THREADS}"

echo "=== AstraLog-HPC on G100 ==="
echo "Job ID:      ${SLURM_JOB_ID:-local}"
echo "Node:        ${SLURM_NODELIST:-unknown}"
echo "Work dir:    ${WORKDIR}"
echo "SIF:         ${SIF}"
echo "Input:       ${INPUT}"
echo "Binary:      ${BIN}"
echo "OMP threads: ${OMP_NUM_THREADS}"
echo "Start:       $(date -Is)"

module purge 2>/dev/null || true
if module is-avail apptainer 2>/dev/null; then
  module load apptainer
elif module is-avail singularity 2>/dev/null; then
  module load singularity
fi

RUNNER=apptainer
if ! command -v apptainer >/dev/null 2>&1; then
  RUNNER=singularity
fi
if ! command -v "${RUNNER}" >/dev/null 2>&1; then
  echo "ERROR: apptainer/singularity not found. Try: module load singularity" >&2
  exit 1
fi

if [[ ! -f "${SIF}" ]]; then
  echo "ERROR: container not found: ${SIF}" >&2
  echo "Download astralog.sif from GitHub Actions (build-singularity artifact)" >&2
  exit 1
fi

for f in "${SENSORS}" "${RULES}" "${INPUT}"; do
  if [[ ! -f "${f}" ]]; then
    echo "ERROR: missing file: ${f}" >&2
    exit 1
  fi
done

rm -f valid_data.csv alarms.log

"${RUNNER}" exec --bind "${WORKDIR}:${WORKDIR}" "${SIF}" \
  "${BIN}" \
    --sensors "${SENSORS}" \
    --rules "${RULES}" \
    --input "${INPUT}"

echo "End:         $(date -Is)"
if [[ -f valid_data.csv ]]; then
  echo "valid_data.csv lines: $(wc -l < valid_data.csv | tr -d ' ')"
else
  echo "valid_data.csv lines: 0 (no NOMINAL timestamps)"
fi
if [[ -f alarms.log ]]; then
  echo "alarms.log lines:     $(wc -l < alarms.log | tr -d ' ')"
else
  echo "alarms.log lines:     0"
fi
