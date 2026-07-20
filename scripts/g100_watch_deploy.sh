#!/usr/bin/env bash
# Long-running poller (alternative to cron). Poll every 30s by default.
#
#   nohup ./scripts/g100_watch_deploy.sh >> ~/astralog/auto_deploy.log 2>&1 &
#
# Override: G100_POLL_SECONDS=60

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
INTERVAL="${G100_POLL_SECONDS:-30}"
PID_FILE="${ASTRALOG_HOME:-${HOME}/astralog}/.watch_deploy.pid"

if [[ -f "${PID_FILE}" ]]; then
  OLD_PID="$(tr -d '\r\n' < "${PID_FILE}")"
  if kill -0 "${OLD_PID}" 2>/dev/null; then
    echo "Watcher already running (pid ${OLD_PID})" >&2
    exit 1
  fi
fi

echo $$ > "${PID_FILE}"
trap 'rm -f "${PID_FILE}"' EXIT

echo "[$(date -Is)] g100_watch_deploy started (every ${INTERVAL}s)"

while true; do
  "${SCRIPT_DIR}/g100_auto_deploy.sh" || true
  sleep "${INTERVAL}"
done
