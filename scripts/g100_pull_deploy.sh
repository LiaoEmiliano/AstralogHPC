#!/usr/bin/env bash
# Pull the latest astralog.sif CI artifact from GitHub and submit a SLURM job on G100.
#
# G100 login requires CINECA 2FA (smallstep); GitHub Actions cannot SSH inbound.
# Run this script ON G100 after a green CI run on main.
#
# Setup (once on G100):
#   export GH_TOKEN="<GitHub PAT with repo + actions:read>"
#   # optional: add to ~/.bashrc
#
# Usage:
#   cd ~/astralog && git pull --ff-only
#   export GH_TOKEN=...
#   ./scripts/g100_pull_deploy.sh
#
# Environment:
#   GH_TOKEN            — required GitHub PAT
#   GITHUB_REPO         — default swampholyten/HuLiaoJi
#   GITHUB_BRANCH       — default main
#   ASTRALOG_HOME       — default ~/astralog
#   G100_JOB_SCRIPT     — default job_omp.sh
#   G100_SLURM_ACCOUNT  — default tra26_trnplm (empty to omit --account)
#   G100_CI_RUN_ID      — optional; default = latest successful CI run on main

set -euo pipefail

REPO="${GITHUB_REPO:-swampholyten/HuLiaoJi}"
BRANCH="${GITHUB_BRANCH:-main}"
WORKDIR="${ASTRALOG_HOME:-${HOME}/astralog}"
JOB_SCRIPT="${G100_JOB_SCRIPT:-job_omp.sh}"
SLURM_ACCOUNT="${G100_SLURM_ACCOUNT:-tra26_trnplm}"
ARTIFACT_NAME="${G100_ARTIFACT_NAME:-astralog-sif}"
WORKFLOW_FILE="${G100_CI_WORKFLOW:-CI.yml}"
API="https://api.github.com/repos/${REPO}"

if [[ -z "${GH_TOKEN:-}" && -f "${HOME}/.astralog/gh_token" ]]; then
  GH_TOKEN="$(tr -d '\r\n' < "${HOME}/.astralog/gh_token")"
  export GH_TOKEN
fi

if [[ -z "${GH_TOKEN:-}" ]]; then
  echo "ERROR: set GH_TOKEN or create ~/.astralog/gh_token (see scripts/g100_setup_auto_deploy.sh)" >&2
  exit 1
fi

auth_header=(-H "Authorization: Bearer ${GH_TOKEN}" -H "Accept: application/vnd.github+json")

resolve_run_id() {
  if [[ -n "${G100_CI_RUN_ID:-}" ]]; then
    printf '%s' "${G100_CI_RUN_ID}"
    return
  fi
  local resp
  resp="$(curl -sS "${auth_header[@]}" \
    "${API}/actions/workflows/${WORKFLOW_FILE}/runs?branch=${BRANCH}&status=success&per_page=1")"
  python3 -c "
import sys, json
data = json.load(sys.stdin)
if 'message' in data and 'workflow_runs' not in data:
    print('API_ERROR:' + data.get('message', 'unknown'))
    sys.exit(0)
runs = data.get('workflow_runs', [])
print(runs[0]['id'] if runs else '')
" <<< "${resp}"
}

RUN_ID="$(resolve_run_id)"
if [[ "${RUN_ID}" == API_ERROR:* ]]; then
  echo "ERROR: GitHub API — ${RUN_ID#API_ERROR:}" >&2
  echo "Check PAT permissions (Contents + Actions read) and repo ${REPO}" >&2
  exit 1
fi
if [[ -z "${RUN_ID}" ]]; then
  echo "ERROR: no successful ${WORKFLOW_FILE} run found on ${BRANCH}" >&2
  echo "Open https://github.com/${REPO}/actions — ensure CI is green on ${BRANCH}" >&2
  echo "If CI only ran on dev: GITHUB_BRANCH=dev $0" >&2
  exit 1
fi
echo "CI run id: ${RUN_ID}"

ARTIFACT_URL="$(curl -sS "${auth_header[@]}" "${API}/actions/runs/${RUN_ID}/artifacts" \
  | python3 -c "
import sys, json
target = '${ARTIFACT_NAME}'
for art in json.load(sys.stdin).get('artifacts', []):
    if art.get('name') == target and not art.get('expired'):
        print(art['archive_download_url'])
        break
")"

if [[ -z "${ARTIFACT_URL}" ]]; then
  echo "ERROR: artifact '${ARTIFACT_NAME}' not found for run ${RUN_ID}" >&2
  exit 1
fi

mkdir -p "${WORKDIR}"
cd "${WORKDIR}"

TMPZIP="$(mktemp "${TMPDIR:-/tmp}/astralog-sif.XXXXXX.zip")"
trap 'rm -f "${TMPZIP}"' EXIT

echo "Downloading ${ARTIFACT_NAME} ..."
curl -sSL "${auth_header[@]}" -o "${TMPZIP}" "${ARTIFACT_URL}"
unzip -o "${TMPZIP}" -d "${WORKDIR}"
test -s "${WORKDIR}/astralog.sif"
ls -lh "${WORKDIR}/astralog.sif"

if [[ -d "${WORKDIR}/.git" ]]; then
  git -C "${WORKDIR}" pull --ff-only || echo "WARN: git pull failed (continuing with existing scripts)"
fi

chmod +x "${WORKDIR}/job.sh" "${WORKDIR}/job_omp.sh" "${WORKDIR}/scripts/g100_container_run.sh" 2>/dev/null || true

if [[ ! -f "${WORKDIR}/${JOB_SCRIPT}" ]]; then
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
printf '%s\n' "${RUN_ID}" > "${WORKDIR}/.last_deployed_ci_run_id"
