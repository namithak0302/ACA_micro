#!/usr/bin/env bash
set -euo pipefail

# One-command reproduction script for ABL2 Project P01
# Runs storage verification, builds all ChampSim binaries, runs simulations,
# analyzes metrics with 95% bootstrap CIs, and regenerates all figures.

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "${ROOT_DIR}"

SPLIT="${SPLIT:-heldout}"
TRACE_DIR="${TRACE_DIR:-$HOME/champsim_traces/dpc4}"
JOBS="${JOBS:-$(nproc 2>/dev/null || echo 4)}"
FAST_FLAG=""
if [ "${FAST_DEV:-0}" = "1" ]; then
  FAST_FLAG="--fast-dev"
fi

echo "=== [1/5] Storage Budget Check ==="
python3 scripts/storage_budget.py

echo "=== [2/5] Build ChampSim DPC-4 Binaries ==="
bash scripts/build_all.sh

echo "=== [3/5] Check/Download Fixed Trace Subset (${SPLIT}) ==="
python3 scripts/download_traces.py --split "${SPLIT}" --trace-dir "${TRACE_DIR}"

echo "=== [4/5] Run Bandwidth-Sweep Experiments (${SPLIT}) ==="
python3 scripts/run_experiments.py --split "${SPLIT}" --trace-dir "${TRACE_DIR}" --jobs "${JOBS}" ${FAST_FLAG}

echo "=== [5/5] Analyze Results (Bootstrap CI) & Regenerate Figures ==="
python3 scripts/analyze_results.py
python3 scripts/plot_figures.py --split "${SPLIT}"

echo "Reproduction complete! Results in results/ and figures in figures/."
