# 24-Hour Work Plan, Individual Learning Log, CO-PO-PSO Mapping & Checklist

## 1. Twenty-Four Hour Work Plan (Project P01)

| Work Component | Planned Hours | Concrete Evidence in Repository / Submission |
| --- | --- | --- |
| Planning, project selection and learning goals | 2 | Project ID `P01`, rationale (Core DPC-4 bandwidth-throttling study), risk & trace-split plan ([traces/trace_selection_rule.md](../traces/trace_selection_rule.md)) |
| Tool set-up and baseline reproduction (build, traces, first run) | 5 | `logs/build_info.txt`, `logs/build.log`, ChampSim commit `6513c5c4...`, DPC4 commit `05168449...`, `results/raw/*/baseline/` |
| Reading at least six papers and writing the gap statement | 4 | 3+ pages handwritten reading notes, 1-page handwritten gap statement, [docs/literature_table.md](literature_table.md) |
| Experiments on the agreed trace subset (human time) | 7 | `configs/*.json`, `prefetcher/*`, `scripts/run_experiments.py`, `logs/run_log.csv`, `results/raw/` |
| Analysis, figures and statistical check | 2 | `results/summary_geomean_ci.csv`, `results/storage_budget.csv`, `figures/fig1..fig5.{png,pdf}` |
| GitHub repository, report (4-6 pages) and PPT (8-10 slides) | 3 | Public GitHub repo with tag/release, `README.md`, `reproduce.sh`, report PDF, editable PPTX |
| Evidence check, faculty verification and submission | 1 | Signed checklist, blank faculty verification page, final `S5CSPE04_ABL2_<USN>_<Name>.pdf` & `.pptx` |
| **Total** | **24** | **Must equal 24 individual self-study hours** |

---

## 2. Individual Learning Log (Fill Dates, Times & Sign Before Submission — Must Total 24 Hours)

| Date | Activity / Topic | Start–End | Hours | Evidence or Learning Produced | Student Sign |
| --- | --- | --- | --- | --- | --- |
| `YYYY-MM-DD` | Project P01 selection, honest-research rules, trace split design | `--:--` | 2.0 | `traces/traces_train.csv`, `traces/traces_heldout.csv` | |
| `YYYY-MM-DD` | ChampSim DPC-4 setup, DRAM counter patch & baseline build | `--:--` | 3.0 | `logs/build_info.txt`, `patches/0001-p01-dram-counters-and-rq-occ-api.patch` | |
| `YYYY-MM-DD` | Pilot baseline reproduction (`FullBW` 4800 vs `LimitBW` 800 MTPS) | `--:--` | 2.0 | Baseline JSON outputs & first bandwidth-sweep plot | |
| `YYYY-MM-DD` | Reading verified papers [1]–[6] and writing handwritten notes | `--:--` | 4.0 | 3+ pages paper notes, 1-page gap statement, `docs/literature_table.md` | |
| `YYYY-MM-DD` | Designing `<= 2 KB` `ThrottleController` (`ba_throttle`, `fdp`, caps) | `--:--` | 3.5 | `prefetcher/common/p01_throttle.h`, `results/storage_budget.csv` | |
| `YYYY-MM-DD` | Running training sweep, tuning epoch/thresholds, held-out runs | `--:--` | 3.5 | `logs/run_log.csv`, `results/raw/train/`, `results/raw/heldout/` | |
| `YYYY-MM-DD` | Bootstrap CI statistical check (`10,000` resamples) & figure generation | `--:--` | 2.0 | `results/summary_geomean_ci.csv`, `figures/*.pdf` | |
| `YYYY-MM-DD` | Drafting 4–6 page paper report, 8–10 slides & GitHub release | `--:--` | 3.0 | Report PDF, PPTX, GitHub release tag | |
| `YYYY-MM-DD` | Final checklist, PDF merge with scans & viva prep | `--:--` | 1.0 | Combined searchable PDF `S5CSPE04_ABL2_USN_Name.pdf` | |
| **Total** | | | **24.0** | | |

---

## 3. Proposed CO, PO and PSO Mapping (Fill Page/Section References After Final Pagination)

| Mapped Outcome | Level | ABL2 Evidence & Proposed Justification | Student Evidence Reference |
| --- | --- | --- | --- |
| **CO2** | Direct (proposed) | Analyse cache organisation, mapping, replacement and DRAM main-memory behaviour using measured accuracy, bus busy time and queue occupancy. | Report Sec. __ / Fig. 1 |
| **CO3** | Direct (proposed) | Relate memory-system prefetch throttling changes to IPC in a pipelined out-of-order core (`576`-entry ROB). | Report Sec. __ / Fig. 2–3 |
| **PO1** Engineering Knowledge | 3 High | Apply computer-architecture fundamentals to L1D/L2C prefetching and DRAM channel contention. | Report Sec. 2–3, `p01_throttle.h` |
| **PO2** Problem Analysis | 3 High | Analyse why `ba_throttle` wins or loses across `SPEC17`, `AIML`, `Graph`, and `Google` using signal ablations. | Report Sec. 5, Fig. 4 |
| **PO3** Design & Development of Solutions | 3 High | Design and test a `464 B` (`<= 2 KB`) epoch-based throttle within DPC-4 `32/128/256 KB` budgets. | `p01_throttle.h`, `storage_budget.csv` |
| **PO4** Investigation of Complex Problems | 3 High | Plan controlled bandwidth sweep (`800–4800` MTPS), strict train/held-out split, and `10,000`-resample bootstrap CIs. | `select_traces.py`, `analyze_results.py` |
| **PO5** Engineering Tool Usage | 3 High | Use ChampSim DPC-4 fork, Docker/GCC build toolchain, Python analysis scripts, and Git version control, stating simulator limits. | `Dockerfile`, `build_all.sh`, Report Sec. 6 |
| **PO10** Communication | 2 Medium | Write a 4–6 page short-paper report and deliver an 8–10 slide presentation. | `S5CSPE04_ABL2_USN_Name.{pdf,pptx}` |
| **PO11** Life-Long Learning | 2 Medium | Independently read and synthesize 6 verified architecture papers (`HPCA`, `MICRO`, `arXiv`). | `docs/literature_table.md` + handwritten notes |
| **PSO1** Computer-Based Systems Dev. | 3 High | Apply microarchitecture knowledge to design and evaluate a memory-hierarchy control module. | Full GitHub repository & `reproduce.sh` |

---

## 4. Student Final Checklist (Verify Every Box Before Submission)

- [ ] Institutional front page completed with Student Name, USN, and Project ID `P01`; marks and evaluator fields left blank.
- [ ] Table of contents completed after final pagination.
- [ ] Tools built; ChampSim commit (`6513c5c45212ca677a9f046a51f278a70b0360f0`) and baseline output recorded.
- [ ] Six verified papers read; at least 3 pages handwritten notes + 1 page handwritten gap statement attached.
- [ ] Fixed 40-trace train/held-out split locked before results; exact storage budget (`464 B <= 2048 B`) included.
- [ ] Geometric-mean speedups, 95% bootstrap CIs, number of traces (`n=20` held-out, `n=20` train), limits, and negative results (if any) stated honestly.
- [ ] GitHub repository public (or shared with Dr. Kallinatha H D), with `README.md`, `LICENSE`, configs, scripts, raw/downloadable results, figure scripts, and release tag.
- [ ] Typed report 4–6 pages (Times New Roman, 12 pt, single spacing, numbered headings/figures/tables); PPT 8–10 slides; CO-PO-PSO mapping filled.
- [ ] 24-hour learning log complete and signed.
- [ ] AI-tool assistance declared honestly in the report; every line of code and text reviewed for viva defense.
- [ ] Combined PDF is searchable and scans are clear; files named `S5CSPE04_ABL2_USN_Name.pdf` and `S5CSPE04_ABL2_USN_Name.pptx`.
