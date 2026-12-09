# Presentation Outline (8–10 Slides, 5–7 Minute Talk) — Project P01

Per ABL2 guidelines: *"Slides must be readable and must not copy paragraphs from the report."* Target: **9 slides** covering Problem, Gap, Method, Set-up, Baseline, Main Result, Analysis, Limits, and Conclusion.

1. **Slide 1 — Title & Problem Statement**
   - Title: *Bandwidth-Adaptive Prefetch Throttling Under Scarce DRAM Bandwidth (P01)*
   - Student Name, USN, Course `S5CSPE04`, Faculty: Dr. Kallinatha H D
   - Visual: Demand miss vs inaccurate prefetch contending for DRAM `RQ` & data bus (`4800` vs `800 MTPS`)

2. **Slide 2 — Literature Gap & Research Question**
   - Summary of 6 verified papers (`FDP 2007`, `Berti 2022`, `Pythia 2021`, `Micro-Armed Bandit 2023`, `ArchAgent v2 2026`, `ChampSim 2022`)
   - Code-verified gap in DPC-4 baseline: `Berti` lacks DRAM pressure feedback; `Pythia` sets `dyn_degrees_type2_hbw = {1,2,4,6}` identical to normal mode
   - Question: Which signal (accuracy, DRAM queue occupancy, or both) matters under `800 MTPS` within `<= 2 KB`?

3. **Slide 3 — Experimental Set-up & Honest Methodology**
   - Pinned commits: ChampSim `6513c5c4`, DPC4 `05168449`
   - Bandwidth sweep: `800 / 1600 / 3200 / 4800 MTPS` (proportional DRAM timings)
   - Fixed pre-registered split: `20` train + `20` held-out traces (`5+5` per suite: `SPEC17`, `AIML`, `Graph`, `Google`)
   - Metrics: Geomean speedup + `95%` bootstrap CI (`10,000` resamples), DRAM bus busy ratio, prefetch accuracy

4. **Slide 4 — Proposed `464-Byte` Throttle Design (`ba_throttle`)**
   - Block diagram: `on_access / on_issue / on_fill` -> `64x24b` lateness table + `40 B` epoch/EWMA state (`232 B` L1D + `232 B` L2C = `464 B <= 2 KB`)
   - Epoch decision rule (`250K` insts): combines `ewma(accuracy)`, `ewma(0.5*BW + 0.5*RQ_occ)`, and `lateness`
   - Preserves Berti/Pythia pattern learning even when `deg_cap == 0`

5. **Slide 5 — Baseline Characterization (4800 -> 800 MTPS)**
   - Embed `figures/fig1_bw_sweep_baseline.png`
   - Key observations across `SPEC17`, `AIML`, `Graph`, `Google` (speedup vs `nopref`, DRAM bus busy %, prefetch accuracy %)

6. **Slide 6 — Main Results at LimitBW (`800 MTPS`)**
   - Embed `figures/fig2_policy_comparison_800mtps.png`
   - Compare `ba_throttle` vs `baseline`, `cap1`, `cap2`, `fdp` with `95%` CIs on `n=20` held-out traces

7. **Slide 7 — Bandwidth Sweep & Signal Ablation Analysis**
   - Embed `figures/fig3_bw_sweep_policies.png` & `figures/fig4_signal_ablation.png`
   - Isolate Accuracy-only vs Queue/BW-only vs Combined; show train vs held-out check (`fig5`)

8. **Slide 8 — Threats to Validity, Limits & Honest Findings**
   - Pilot size (`40/610` traces) & bootstrap CI width
   - Hardware telemetry scope (`get_dram_rq_occ()`), single-core (`1C`) scope, negative-result disclosure if applicable

9. **Slide 9 — Conclusion, GitHub Artifact & CO-PO-PSO Link**
   - Key takeaway + `reproduce.sh` / `reproduce.ps1` one-command workflow
   - Storage compliance (`30,172 B <= 32 KiB` L1D; `464 B <= 2 KiB` throttle)
   - Link to `CO2`, `CO3`, `PO1–PO5`, `PO10–PO11`, `PSO1`
