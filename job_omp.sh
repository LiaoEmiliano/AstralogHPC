#!/bin/bash
#SBATCH --job-name=astralog-omp
#SBATCH --output=slurm-omp-%j.out
#SBATCH --error=slurm-omp-%j.err
#SBATCH --time=00:30:00
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --cpus-per-task=4
#SBATCH --mem=4G
#SBATCH --partition=g100_usr_prod
# OpenMP job: uses astralog-omp inside the Singularity container.
# OMP_NUM_THREADS defaults to SLURM_CPUS_PER_TASK (4).

export ASTRALOG_BIN=astralog-omp

# SLURM copies the job script to spool; use submit dir (where sbatch was run).
SCRIPT_DIR="${SLURM_SUBMIT_DIR:-$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)}"
# shellcheck source=scripts/g100_container_run.sh
source "${SCRIPT_DIR}/scripts/g100_container_run.sh"
