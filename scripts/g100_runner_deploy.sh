#!/usr/bin/env bash
# Run on G100 via self-hosted GitHub Actions runner (immediate after CI, no polling).
set -euo pipefail

WORKDIR="${ASTRALOG_HOME:-${HOME}/astralog}"
SIF_SRC="${1:-./astralog.sif}"
JOB_SCRIPT="${G100_JOB_SCRIPT:-job_omp.sh}"
SLURM_ACCOUNT="${G100_SLURM_ACCOUNT:-tra26_trnplm}"

if [[ ! -s "${SIF_SRC}" ]]; then
  echo "ERROR: missing ${SIF_SRC}" >&2
  exit 1
fi

mkdir -p "${WORKDIR}"
cp -f "${SIF_SRC}" "${WORKDIR}/astralog.sif"
ls -lh "${WORKDIR}/astralog.sif"

cd "${WORKDIR}"
if [[ -d .git ]]; then
  git pull --ff-only
fi

chmod +x job.sh job_omp.sh scripts/g100_container_run.sh 2>/dev/null || true

if [[ ! -f "${JOB_SCRIPT}" ]]; then
  echo "ERROR: ${WORKDIR}/${JOB_SCRIPT} not found" >&2
  exit 1
fi

if [[ -n "${SLURM_ACCOUNT}" ]]; then
  JOB_ID="$(sbatch --account="${SLURM_ACCOUNT}" --parsable "${JOB_SCRIPT}")"
else
  JOB_ID="$(sbatch --parsable "${JOB_SCRIPT}")"
fi

if [[ "${JOB_SCRIPT}" == "job_omp.sh" ]]; then
  LOG="slurm-omp-${JOB_ID}.out"
else
  LOG="slurm-${JOB_ID}.out"
fi

echo "Submitted ${JOB_SCRIPT} → SLURM job ${JOB_ID}"
echo "Log: ${WORKDIR}/${LOG}"
