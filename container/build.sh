#!/usr/bin/env bash
# Build the AstraLog Singularity image from the repository root.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

DEF="${ROOT}/container/astralog.def"
OUT="${1:-${ROOT}/astralog.sif}"

if ! command -v singularity >/dev/null 2>&1 && ! command -v apptainer >/dev/null 2>&1; then
  echo "Error: singularity or apptainer is required on PATH." >&2
  exit 1
fi

RUNNER=(singularity)
if ! command -v singularity >/dev/null 2>&1; then
  RUNNER=(apptainer)
fi

echo "Building ${OUT} from ${DEF} ..." >&2

if "${RUNNER[@]}" build --help 2>&1 | grep -q fakeroot; then
  "${RUNNER[@]}" build --fakeroot "$OUT" "$DEF"
elif sudo -n true 2>/dev/null; then
  sudo "${RUNNER[@]}" build "$OUT" "$DEF"
else
  echo "Run with sudo or enable fakeroot: singularity build --fakeroot ..." >&2
  exit 1
fi

echo "Done: ${OUT}" >&2
"${RUNNER[@]}" test "$OUT"
