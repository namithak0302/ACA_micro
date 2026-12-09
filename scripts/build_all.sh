#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
bash "${ROOT_DIR}/scripts/setup_repos.sh"
CHAMPSIM_DIR="${ROOT_DIR}/ChampSim"
DPC4_DIR="${ROOT_DIR}/DPC4"
CONFIG_DIR="${ROOT_DIR}/configs"
PREF_DIR="${ROOT_DIR}/prefetcher"
LOG_DIR="${ROOT_DIR}/logs"
mkdir -p "${LOG_DIR}"

{
  echo "=== Build Timestamp (UTC): $(date -u +%Y-%m-%dT%H:%M:%SZ) ==="
  echo "ChampSim commit: $(git -C "${CHAMPSIM_DIR}" rev-parse HEAD)"
  echo "DPC4 commit: $(git -C "${DPC4_DIR}" rev-parse HEAD)"
  echo "Compiler: $(g++ --version | head -n 1)"
} | tee "${LOG_DIR}/build_info.txt"

cd "${CHAMPSIM_DIR}"

# Ensure vcpkg dependencies are installed
if [ ! -d "${CHAMPSIM_DIR}/vcpkg_installed" ]; then
  echo "[build_all] Bootstrapping vcpkg and installing ChampSim dependencies..."
  git submodule update --init --recursive
  ./vcpkg/bootstrap-vcpkg.sh -disableMetrics
  ./vcpkg/vcpkg install
fi

# Optionally limit which configs are built via CONFIG_GLOB (default: all *.json)
CONFIG_GLOB="${CONFIG_GLOB:-*.json}"
CONFIG_FILES=( "${CONFIG_DIR}"/${CONFIG_GLOB} )

echo "[build_all] Configuring ${#CONFIG_FILES[@]} build(s)..."
./config.sh \
  --prefetcher-dir "${PREF_DIR}" \
  --no-compile-all-modules \
  --bindir "${CHAMPSIM_DIR}/bin" \
  --join chain \
  "${CONFIG_FILES[@]}" 2>&1 | tee "${LOG_DIR}/config.log"

NPROC="$(nproc 2>/dev/null || echo 4)"
echo "[build_all] Building with make -j${NPROC}..."
make -j"${NPROC}" 2>&1 | tee "${LOG_DIR}/build.log"

echo "[build_all] Built binaries:"
ls -lh "${CHAMPSIM_DIR}/bin" | tee -a "${LOG_DIR}/build_info.txt"
