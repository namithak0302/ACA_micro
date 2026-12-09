# ABL2 Project P01: Bandwidth-Adaptive Prefetch Throttling When DRAM Bandwidth Is Scarce

**Course:** Advanced Computer Architecture & Parallel Processing (`S5CSPE04`, V Semester CS, Odd Sem 2026-27)  
**Institution:** Siddaganga Institute of Technology, Tumakuru  
**Track:** A. Prefetching (DPC-4) — Core Project `P01`  
**Student:** `[Student Name]` | **USN:** `[USN]`

---

## 1. Repository Provenance & Fixed Versions

Per the ABL2 **Rules for Honest Research**, base repository commits and trace splits were fixed prior to running experiments:

- **ChampSim (DPC-4 fork):** `https://github.com/CMU-SAFARI/ChampSim` — pinned commit `6513c5c45212ca677a9f046a51f278a70b0360f0`
- **DPC-4 Infrastructure & Manifest:** `https://github.com/CMU-SAFARI/DPC4` — pinned commit `051684493c8439312b9c4c3af38fa25100834afa`
- **Core Simulator Patch:** [patches/0001-p01-dram-counters-and-rq-occ-api.patch](patches/0001-p01-dram-counters-and-rq-occ-api.patch) (adds ROI `DBUS BUSY CYCLES`, `DBUS TOTAL CYCLES`, `DBUS BUSY RATIO`, `AVG RQ OCCUPANCY`, `AVG WQ OCCUPANCY`, and `get_dram_rq_occ()` to `inc/dpc_api.h`)
- **Baseline Prefetchers:** `Berti` at L1D + `Pythia` at L2C (`no` at LLC, DRRIP at LLC)

---

## 2. Project Structure

```text
ACA_micro/
├── ChampSim/                 # Cloned DPC-4 ChampSim fork (commit 6513c5c...)
├── DPC4/                     # Cloned DPC-4 repo (commit 0516844...)
├── patches/                  # Minimal DRAM counter & RQ-occupancy telemetry patch
├── prefetcher/
│   ├── common/p01_throttle.h # Shared <=2 KB epoch-based throttle controller
│   ├── berti_p01/            # Parameterized Berti + P01 throttle wrapper
│   ├── pythia_p01/           # Parameterized Pythia + P01 throttle wrapper
│   └── {berti,pythia}_{ba,fdp,cap1,cap2,qonly,acconly}/
├── configs/                  # 32 JSON configs: {800,1600,3200,4800} MTPS x 8 policies
├── traces/                   # Fixed 40-trace stratified split (20 train / 20 held-out)
├── scripts/
│   ├── select_traces.py      # Deterministic stratified trace selector
│   ├── generate_configs.py   # Generates 32 JSON configs & 12 thin module wrappers
│   ├── build_all.sh          # Builds all ChampSim binaries + records build_info.txt
│   ├── download_traces.py    # Disk-checked resumable downloader (outside OneDrive)
│   ├── run_experiments.py    # Parallel simulation runner + run_log.csv
│   ├── analyze_results.py    # Computes geomean speedup + 95% bootstrap CIs (10k resamples)
│   ├── plot_figures.py       # Regenerates all figures in figures/
│   └── storage_budget.py     # Exact byte-by-byte DPC-4 & 2 KB budget verification
├── docs/                     # Literature table, gap statement, learning log, report & slide skeletons
├── results/                  # Storage table & generated simulation CSV summaries
├── figures/                  # Regenerated PNG & PDF plots
├── Dockerfile                # Reproducible Ubuntu 24.04 + GCC/vcpkg environment
├── reproduce.sh              # One-command Linux/WSL/Docker reproduction script
└── reproduce.ps1             # One-command Windows + Docker reproduction script
```

---

## 3. Policies & Bandwidth Sweep

All policies are evaluated across **800, 1600, 3200, and 4800 MTPS** single-core DRAM configurations (scaling `tCAS`, `tRCD`, `tRP`, `tRAS` identically to `1C.limitBW.baseline.json` and `1C.fullBW.baseline.json`):

| Policy | L1D | L2C | Description |
| --- | --- | --- | --- |
| `nopref` | `no` | `no` | No-prefetch reference |
| `baseline` | `berti` | `pythia` | Unmodified DPC-4 baseline |
| `cap1` | `berti_cap1` | `pythia_cap1` | Fixed degree cap = 1 |
| `cap2` | `berti_cap2` | `pythia_cap2` | Fixed degree cap = 2 |
| `fdp` | `berti_fdp` | `pythia_fdp` | Feedback-Directed Prefetching baseline (Srinath et al., HPCA 2007) |
| `ba_throttle` | `berti_ba` | `pythia_ba` | **P01 Bandwidth-Adaptive Throttle** (Accuracy + DRAM RQ Occ + BW + Lateness) |
| `ba_qonly` | `berti_qonly` | `pythia_qonly` | Signal ablation: DRAM RQ occupancy + BW only |
| `ba_acconly` | `berti_acconly` | `pythia_acconly` | Signal ablation: Prefetch accuracy only |

### Storage Budget Summary (`scripts/storage_budget.py`)

- **L1D Berti Baseline:** `29,940 B` (`29.24 KiB`) — within 32 KiB DPC-4 L1D budget
- **L1D P01 Throttle:** `232 B` (`64 x 24b` inflight lateness table = `192 B` + `40 B` epoch/EWMA state) -> Total L1D = `30,172 B` (`29.46 KiB <= 32 KiB`)
- **L2C P01 Throttle:** `232 B` (`192 B` + `40 B`)
- **Combined Throttle Overhead (L1D + L2C):** **`464 B` (`0.453 KiB`)**, well below the `2 KB (2048 B)` P01 limit.

---

## 4. One-Command Reproduction

### Linux / WSL2
```bash
# Optional: FAST_DEV=1 for 10M warmup + 40M sim pilot; omit for 50M warmup + 200M sim
SPLIT=heldout TRACE_DIR="$HOME/champsim_traces/dpc4" bash reproduce.sh
```

### Windows (via Docker Desktop)
Start Docker Desktop, then run:
```powershell
.\reproduce.ps1 -Split heldout -TraceDir "C:\champsim_traces\dpc4"
```

### Regenerating Figures Only (from existing `results/raw/`)
```bash
python3 scripts/analyze_results.py
python3 scripts/plot_figures.py --split heldout
```
