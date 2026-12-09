# Typed Paper Report Skeleton (4–6 Pages, Times New Roman 12 pt, Single Spaced)

> **Instructions:** Export to Word/LaTeX using **Times New Roman, 12 pt, single spacing, numbered headings, numbered figures and tables, and page numbers** (target length: **4–6 pages** excluding front page, TOC, handwritten scans, appendices, and PPT handout). Populate **every** `[RUN RESULT]` placeholder strictly from `results/summary_geomean_ci.csv` and `results/summary_per_trace.csv` after running ChampSim — **never** invent numbers.

---

# Bandwidth-Adaptive Prefetch Throttling Under Scarce DRAM Bandwidth in DPC-4

**Author:** `[Student Name]` (`[USN]`) — Department of Computer Science & Engineering, Siddaganga Institute of Technology, Tumakuru

## Abstract (~150 words)
Hardware data prefetchers hide main-memory latency when DRAM bandwidth is abundant, but inaccurate or overly aggressive prefetches contend with demand misses for scarce data-bus cycles and read-queue slots under constrained memory bandwidth. Using the 4th Data Prefetching Championship (DPC-4) ChampSim infrastructure (`Berti` at L1D, `Pythia` at L2C), we evaluate prefetching behaviour across a DRAM bandwidth sweep from `4800 MTPS` (`FullBW`) to `800 MTPS` (`LimitBW`) on a pre-registered, subcategory-stratified 40-trace subset (`20` training, `20` held-out) spanning `SPEC17`, `AIML`, `Graph`, and `Google`. We design a `464-byte` (`<= 2 KB`) epoch-based bandwidth-adaptive throttle (`ba_throttle`) combining prefetch accuracy, DRAM read-queue occupancy, DRAM bus utilization, and prefetch lateness, and compare it against unthrottled `Berti+Pythia`, fixed degree caps (`cap=1`, `cap=2`), a Feedback-Directed Prefetching (`fdp`) baseline, and single-signal ablations. On the held-out traces at `800 MTPS`, `ba_throttle` achieves `[RUN RESULT: geomean % (95% CI)]` speedup over the unthrottled baseline `[state honestly whether gain exceeds CI and whether it beats fixed caps]`.

---

## 1. Introduction
- Pipelined out-of-order processors (`576`-entry ROB in DPC-4) depend on L1D/L2C prefetching to tolerate off-chip DRAM latency, yet DRAM channel bandwidth is finite.
- DPC-4 separately evaluates `1C.fullBW` (`4800 MTPS`) and `1C.limitBW` (`800 MTPS`). When bandwidth drops 6x, inaccurate prefetches stall demand misses in the DRAM read queue (`RQ`) and data bus.
- **Contributions:**
  1. Reproducible instrumentation of ChampSim DPC-4 (`commit 6513c5c4`) exposing ROI DRAM bus busy ratio and read-queue occupancy (`get_dram_rq_occ()`).
  2. Empirical characterization of `Berti+Pythia` across `800 / 1600 / 3200 / 4800 MTPS` on four workload suites (`SPEC17`, `AIML`, `Graph`, `Google`).
  3. A `464 B` (`232 B` L1D + `232 B` L2C) epoch throttle (`ba_throttle`) plus controlled comparisons against fixed degree caps, FDP, and signal ablations (`queue-only`, `accuracy-only`), evaluated with a strict pre-fixed train/held-out split and `10,000`-resample bootstrap confidence intervals.

## 2. Background and Related Work
- Summarize the six verified papers from [docs/literature_table.md](literature_table.md):
  - **FDP** [Srinath et al., HPCA 2007]: epoch feedback using accuracy, lateness, and pollution across 5 aggressiveness levels.
  - **Berti** [Navarro-Torres et al., MICRO 2022]: L1D local-delta prefetcher (`29,940 B`), confidence-gated bursts (`max 3` + `1` lookahead), no DRAM pressure feedback.
  - **Pythia** [Bera et al., MICRO 2021]: L2C SARSA RL prefetcher (`get_dram_bw()` adjusts incorrect penalty `-8 -> -14`, but `dyn_degrees_type2_hbw` remains `{1,2,4,6}` in DPC-4 `pythia_params.h`).
  - **Micro-Armed Bandit** [Gerogiannis et al., MICRO 2023] & **ArchAgent v2** [Gonzalez et al., arXiv 2026]: motivation for lightweight runtime control and why `LimitBW` separates prefetchers most.
  - **ChampSim** [Gober et al., arXiv 2022]: cycle-level simulation methodology.

## 3. Method and Throttle Design
### 3.1 Simulator Setup and Instrumentation
- ChampSim DPC-4 fork commit `6513c5c45212ca677a9f046a51f278a70b0360f0`; DPC4 manifest commit `051684493c8439312b9c4c3af38fa25100834afa`.
- Configurations: `1C` out-of-order core (`4 GHz`, `576` ROB), `L1D` (`64x12`, `berti`), `L2C` (`2048x16`, `pythia`), `LLC` (`4096x12`, `drrip`, `no` prefetcher), 1-channel DDR5/DDR4-style physical memory swept across `800`, `1600`, `3200`, `4800 MTPS` with proportional `tCAS/tRCD/tRP/tRAS` (`6/6/6/13` to `36/36/36/78`).
- Warmup: `[50M / 200M]` instructions; ROI measurement: `[200M / 500M]` instructions.

### 3.2 Pre-Registered Trace Selection and Train/Held-Out Split
- Describe the deterministic subcategory-stratified selection from `DPC4/scripts/dpc.1c.csv` (`40` traces total: `5` train + `5` held-out per suite; `27.99 GiB` train, `33.92 GiB` held-out).
- Tuning performed **only** on the `20` training traces; final comparison reported on both `20` held-out and `20` training traces.

### 3.3 `464-Byte` Bandwidth-Adaptive Throttle (`ba_throttle`)
- **Signals sampled per epoch (`250K` retired instructions):**
  - Prefetch accuracy: `ewma(pf_useful / max(pf_issued, 1))`
  - DRAM contention pressure: `0.5 * bw + 0.5 * rq_occ` from `get_dram_bw()` and `get_dram_rq_occ()`
  - Prefetch lateness: 64-entry `24-bit` direct-mapped in-flight prefetch table (`192 B`)
- **Control law:** Hysteresis-damped degree cap `deg_cap` in `[0, 4]` (L1D) and `[0, 6]` (L2C); learning tables continue updating when `deg_cap == 0` so pattern history is preserved.
- **Table 1 — Hardware Storage Breakdown (`results/storage_budget.csv`):**

| Component | Structure | Bits | Bytes |
| --- | --- | ---: | ---: |
| L1D Baseline (`Berti`) | Current/PrevReq/PrevPref/Record/IP tables | 239,472 | 29,940 |
| L1D `P01ThrottleController` | 64x24b Inflight Table + 40 B Epoch/EWMA State | 1,856 | 232 |
| L2C `P01ThrottleController` | 64x24b Inflight Table + 40 B Epoch/EWMA State | 1,856 | 232 |
| **Combined Added Throttle** | **L1D + L2C (`<= 2048 B` limit)** | **3,712** | **464 (0.453 KiB)** |

## 4. Results
*(Populate Tables 2–3 and Figures 1–5 strictly from `results/summary_geomean_ci.csv` after running ChampSim.)*

- **Figure 1 (`figures/fig1_bw_sweep_baseline.png`):** Baseline speedup vs `nopref`, DRAM bus busy ratio (%), and prefetch accuracy (%) across `800–4800 MTPS` on the `n=20` held-out traces.
- **Table 2 — Held-Out Geometric-Mean Speedup vs Unthrottled Baseline (`95%` Bootstrap CI, `10,000` Resamples, `n=5` per suite, `n=20` overall):**

| BW (MTPS) | Policy | SPEC17 (`n=5`) | AIML (`n=5`) | Graph (`n=5`) | Google (`n=5`) | Overall (`n=20`) |
| ---: | --- | --- | --- | --- | --- | --- |
| 800 | `cap1` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` |
| 800 | `cap2` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` |
| 800 | `fdp` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` |
| 800 | `ba_throttle` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` |
| 1600 | `ba_throttle` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` |
| 3200 | `ba_throttle` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` |
| 4800 | `ba_throttle` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` | `[RUN RESULT]` |

- **Figure 2 (`figures/fig2_policy_comparison_800mtps.png`):** Policy comparison at `800 MTPS` (`LimitBW`) on held-out traces with `95%` bootstrap CIs.
- **Figure 3 (`figures/fig3_bw_sweep_policies.png`):** Overall speedup vs DRAM bandwidth (`800–4800 MTPS`).
- **Figure 4 (`figures/fig4_signal_ablation.png`):** Signal ablation (`ba_throttle` vs `ba_qonly` vs `ba_acconly` vs `fdp`) at `800 MTPS`.
- **Figure 5 (`figures/fig5_train_vs_heldout.png`):** Training (`n=20`) vs held-out (`n=20`) comparison at `800 MTPS`.

## 5. Discussion, Negative Results, and Threats to Validity
- **What worked & what did not:** Explain per-suite winners/losers (`SPEC17` vs `AIML` streaming vs `Graph` irregular vs `Google` frontend-bound).
- **Honest Negative-Result Assessment:** Explicitly evaluate whether `ba_throttle`'s 95% bootstrap CI beats fixed caps (`cap1`/`cap2`) and `fdp`. If the CI overlaps `1.00x` or fixed caps, report that honestly as a negative/inconclusive finding per ABL2 rules.
- **Threats to Validity & Limits:**
  - Pilot subset (`40 / 610` traces, `5` per suite per split) yields wider bootstrap CIs than a full `610`-trace sweep.
  - `get_dram_rq_occ()` extends `dpc_api.h` beyond stock DPC-4 (`get_dram_bw()` only); we report `ba_qonly` / `ba_acconly` ablations to isolate its marginal value.
  - Single-core (`1C`) study only; multi-core fairness (`4C`) is deferred to future work (P06).

## 6. Conclusion and Future Work
- Summarize key takeaways on DRAM bus busy ratio, prefetch accuracy, and lightweight degree throttling.

## Acknowledgement of AI-Tool Assistance
- Disclose any AI assistance used for code scaffolding, scripts, or editing, confirming that every line of code, configuration, and output was reviewed and verified by the author.

## References
Cite `[R13]`, `[R24]`, `[R25]`, `[R26]`, `[R43]`, `[R65]` from Annexure D (`docs/literature_table.md`).
