#!/bin/bash
#SBATCH --job-name=astralog
#SBATCH --output=slurm-%j.out
#SBATCH --error=slurm-%j.err
#SBATCH --time=00:30:00
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --cpus-per-task=4
#SBATCH --mem=4G
# G100 partitions: https://docs.hpc.cineca.it/hpc/galileo.html
#SBATCH --partition=g100_usr_prod
# Uncomment if sbatch reports "invalid account":
# #SBATCH --account=YOUR_PROJECT_ACCOUNT

export ASTRALOG_BIN="${ASTRALOG_BIN:-astralog-seq}"

# SLURM copies the job script to spool; use submit dir (where sbatch was run).
SCRIPT_DIR="${SLURM_SUBMIT_DIR:-$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)}"
# shellcheck source=scripts/g100_container_run.sh
source "${SCRIPT_DIR}/scripts/g100_container_run.sh"
