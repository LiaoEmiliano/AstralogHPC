#!/usr/bin/env bash
# Poll GitHub for a new green CI run on main; pull astralog.sif and sbatch when it changes.
#
# Satisfies "auto-run on G100 after each push to main":
#   push → GitHub CI builds astralog.sif → this script (cron every 2 min) detects new run → sbatch
#
# Setup once on G100: ./scripts/g100_setup_auto_deploy.sh

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WORKDIR="${ASTRALOG_HOME:-${HOME}/astralog}"
TOKEN_FILE="${G100_GH_TOKEN_FILE:-${HOME}/.astralog/gh_token}"
STATE_FILE="${WORKDIR}/.last_deployed_ci_run_id"
LOG_PREFIX="[$(date -Is)]"

REPO="${GITHUB_REPO:-swampholyten/HuLiaoJi}"
BRANCH="${GITHUB_BRANCH:-main}"
WORKFLOW_FILE="${G100_CI_WORKFLOW:-CI.yml}"
API="https://api.github.com/repos/${REPO}"

log() { echo "${LOG_PREFIX} $*"; }

if [[ -z "${GH_TOKEN:-}" && -f "${TOKEN_FILE}" ]]; then
  GH_TOKEN="$(tr -d '\r\n' < "${TOKEN_FILE}")"
  export GH_TOKEN
fi

if [[ -z "${GH_TOKEN:-}" ]]; then
  log "ERROR: set GH_TOKEN or create ${TOKEN_FILE} (run scripts/g100_setup_auto_deploy.sh)"
  exit 1
fi

if [[ -d "${WORKDIR}/.git" ]]; then
  git -C "${WORKDIR}" pull -q --ff-only || log "WARN: git pull failed"
fi

auth_header=(-H "Authorization: Bearer ${GH_TOKEN}" -H "Accept: application/vnd.github+json")

read -r LATEST_RUN LATEST_SHA <<< "$(curl -sS "${auth_header[@]}" \
  "${API}/actions/workflows/${WORKFLOW_FILE}/runs?branch=${BRANCH}&status=success&per_page=1" \
  | python3 -c "
import sys, json
runs = json.load(sys.stdin).get('workflow_runs', [])
if not runs:
    print(' ', end='')
else:
    r = runs[0]
    print(r['id'], r.get('head_sha', '')[:12])
")"

if [[ -z "${LATEST_RUN// }" ]]; then
  log "No successful ${WORKFLOW_FILE} on ${BRANCH} yet; waiting for next push"
  exit 0
fi

LAST_DEPLOYED=""
if [[ -f "${STATE_FILE}" ]]; then
  LAST_DEPLOYED="$(tr -d '\r\n' < "${STATE_FILE}")"
fi

if [[ "${LATEST_RUN}" == "${LAST_DEPLOYED}" ]]; then
  log "Up to date (CI run ${LATEST_RUN}, commit ${LATEST_SHA})"
  exit 0
fi

log "New push detected → CI run ${LATEST_RUN} commit ${LATEST_SHA} (was ${LAST_DEPLOYED:-none})"
export G100_CI_RUN_ID="${LATEST_RUN}"
"${SCRIPT_DIR}/g100_pull_deploy.sh"
printf '%s\n' "${LATEST_RUN}" > "${STATE_FILE}"
log "Deployed; next check via cron/watch"
