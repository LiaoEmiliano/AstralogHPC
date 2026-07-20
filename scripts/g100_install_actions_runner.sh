#!/usr/bin/env bash
# Install a GitHub Actions self-hosted runner on G100 for instant deploy after each push.
#
# After setup, set repo variable G100_SELF_HOSTED=true (Settings → Variables → Actions).
# Then: push main → CI green → runner sbatch within seconds (no polling delay).
#
# Prerequisites on G100: outbound HTTPS to github.com, step ssh login session or tmux.
#
# Usage:
#   cd ~/astralog && git pull --ff-only
#   ./scripts/g100_install_actions_runner.sh

set -euo pipefail

ASTRALOG_HOME="${ASTRALOG_HOME:-${HOME}/astralog}"
RUNNER_DIR="${G100_RUNNER_DIR:-${HOME}/actions-runner}"
REPO="${GITHUB_REPO:-swampholyten/HuLiaoJi}"
RUNNER_VERSION="${G100_RUNNER_VERSION:-2.321.0}"

echo "=== GitHub self-hosted runner on G100 (instant deploy) ==="
echo "Repo:   ${REPO}"
echo "Dir:    ${RUNNER_DIR}"
echo ""

if [[ ! -d "${ASTRALOG_HOME}/.git" ]]; then
  echo "ERROR: clone repo to ${ASTRALOG_HOME} first" >&2
  exit 1
fi

mkdir -p "${RUNNER_DIR}"
cd "${RUNNER_DIR}"

if [[ ! -f ./config.sh ]]; then
  ARCH="x64"
  FILE="actions-runner-linux-${ARCH}-${RUNNER_VERSION}.tar.gz"
  URL="https://github.com/actions/runner/releases/download/v${RUNNER_VERSION}/${FILE}"
  echo "Downloading runner ${RUNNER_VERSION} ..."
  curl -sSL -o "${FILE}" "${URL}"
  tar xzf "${FILE}"
  rm -f "${FILE}"
fi

echo ""
echo "1. Open: https://github.com/${REPO}/settings/actions/runners/new"
echo "2. Choose Linux x64, copy the ./config.sh ... token line"
echo "3. Paste it below (one line):"
read -r CONFIG_CMD

if [[ -z "${CONFIG_CMD}" ]]; then
  echo "ERROR: empty config command" >&2
  exit 1
fi

eval "${CONFIG_CMD} --unattended --labels g100" 2>/dev/null || eval "${CONFIG_CMD} --labels g100"

echo ""
echo "Install as service? (needs sudo; often unavailable on HPC) [y/N]"
read -r svc
if [[ "${svc}" == [yY] ]]; then
  sudo ./svc.sh install || echo "WARN: svc install failed; use tmux/nohup below"
  sudo ./svc.sh start || true
else
  echo ""
  echo "Start runner in tmux (keep alive after logout):"
  echo "  tmux new -s gh-runner"
  echo "  cd ${RUNNER_DIR} && ./run.sh"
  echo "  # Ctrl+B D to detach"
  echo ""
  read -r -p "Start ./run.sh in background now? [Y/n] " start_now
  if [[ "${start_now}" != [nN] ]]; then
    nohup ./run.sh >> "${ASTRALOG_HOME}/actions-runner.log" 2>&1 &
    echo "Runner pid $! — log: ${ASTRALOG_HOME}/actions-runner.log"
  fi
fi

echo ""
echo "4. GitHub → ${REPO} → Settings → Secrets and variables → Actions → Variables"
echo "   Add:  G100_SELF_HOSTED = true"
echo ""
echo "5. Optional secret: G100_SLURM_ACCOUNT = tra26_trnplm"
echo ""
echo "Test: push to main → CI green → Deploy workflow → job 'Run on G100' should sbatch immediately."
