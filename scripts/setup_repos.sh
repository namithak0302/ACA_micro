#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CHAMPSIM_COMMIT="6513c5c45212ca677a9f046a51f278a70b0360f0"
DPC4_COMMIT="051684493c8439312b9c4c3af38fa25100834afa"
PATCH_FILE="${ROOT_DIR}/patches/0001-p01-dram-counters-and-rq-occ-api.patch"

if [ ! -d "${ROOT_DIR}/ChampSim/.git" ]; then
  git clone https://github.com/CMU-SAFARI/ChampSim.git "${ROOT_DIR}/ChampSim"
fi
git -C "${ROOT_DIR}/ChampSim" checkout "${CHAMPSIM_COMMIT}"

if [ ! -d "${ROOT_DIR}/DPC4/.git" ]; then
  git clone https://github.com/CMU-SAFARI/DPC4.git "${ROOT_DIR}/DPC4"
fi
git -C "${ROOT_DIR}/DPC4" checkout "${DPC4_COMMIT}"

# Apply P01 DRAM counter & RQ-occupancy telemetry patch idempotently
if git -C "${ROOT_DIR}/ChampSim" apply --check "${PATCH_FILE}" >/dev/null 2>&1; then
  git -C "${ROOT_DIR}/ChampSim" apply "${PATCH_FILE}"
  echo "[setup_repos] Applied ${PATCH_FILE}"
else
  echo "[setup_repos] Patch already applied (or workspace already modified)."
fi
