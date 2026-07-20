#!/usr/bin/env bash
# One-time setup on G100: auto-run after each push to main.
#
# Mode A — instant (recommended): ./scripts/g100_install_actions_runner.sh
#   + repo variable G100_SELF_HOSTED=true
#
# Mode B — poll every 30s (this script): no GitHub runner needed

set -euo pipefail

ASTRALOG_HOME="${ASTRALOG_HOME:-${HOME}/astralog}"
TOKEN_DIR="${HOME}/.astralog"
TOKEN_FILE="${TOKEN_DIR}/gh_token"
POLL_SECONDS="${G100_POLL_SECONDS:-30}"

echo "=== AstraLog: auto-run on G100 after each push to main ==="
echo ""
echo "  Mode A (instant):  ./scripts/g100_install_actions_runner.sh"
echo "                     + GitHub variable G100_SELF_HOSTED=true"
echo ""
echo "  Mode B (this):     poll GitHub every ${POLL_SECONDS}s after CI green"
echo ""
echo "Repo: ${ASTRALOG_HOME}"
echo ""

mkdir -p "${TOKEN_DIR}" "${ASTRALOG_HOME}"

if [[ -f "${TOKEN_FILE}" ]]; then
  read -r -p "Token file exists. Overwrite? [y/N] " ans
  [[ "${ans}" == [yY] ]] && rm -f "${TOKEN_FILE}"
fi

if [[ ! -f "${TOKEN_FILE}" ]]; then
  echo "GitHub PAT: contents:read + actions:read (repo swampholyten/HuLiaoJi)"
  read -r -s -p "Paste GH_TOKEN: " GH_TOKEN
  echo ""
  [[ -n "${GH_TOKEN}" ]] || { echo "ERROR: empty token" >&2; exit 1; }
  printf '%s' "${GH_TOKEN}" > "${TOKEN_FILE}"
  chmod 600 "${TOKEN_FILE}"
fi

chmod +x "${ASTRALOG_HOME}/scripts/g100_auto_deploy.sh" \
         "${ASTRALOG_HOME}/scripts/g100_pull_deploy.sh" \
         "${ASTRALOG_HOME}/scripts/g100_watch_deploy.sh" 2>/dev/null || true

# Stop old watcher if any
PID_FILE="${ASTRALOG_HOME}/.watch_deploy.pid"
if [[ -f "${PID_FILE}" ]]; then
  OLD="$(tr -d '\r\n' < "${PID_FILE}")"
  kill "${OLD}" 2>/dev/null || true
  rm -f "${PID_FILE}"
fi

export G100_POLL_SECONDS="${POLL_SECONDS}"
nohup "${ASTRALOG_HOME}/scripts/g100_watch_deploy.sh" >> "${ASTRALOG_HOME}/auto_deploy.log" 2>&1 &
echo "Started watcher pid $! (every ${POLL_SECONDS}s)"
echo "Log: ${ASTRALOG_HOME}/auto_deploy.log"

read -r -p "Run deploy check now? [Y/n] " run_now
if [[ "${run_now}" != [nN] ]]; then
  ASTRALOG_HOME="${ASTRALOG_HOME}" "${ASTRALOG_HOME}/scripts/g100_auto_deploy.sh"
fi

echo ""
echo "Timeline after push to main:"
echo "  ~5–10 min  GitHub CI builds astralog.sif"
echo "  +${POLL_SECONDS}s max  watcher detects green CI → sbatch"
echo ""
echo "For zero extra delay, use Mode A (self-hosted runner)."
