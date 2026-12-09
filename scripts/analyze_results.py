#!/usr/bin/env python3
"""Parse ChampSim JSON outputs and compute per-suite geomean speedup with 95% bootstrap CIs."""

from __future__ import annotations

import argparse
import csv
import json
import math
import re
from pathlib import Path

import numpy as np
import pandas as pd

SUITES = ["SPEC17", "AIML", "Graph", "Google"]
BOOTSTRAP_RESAMPLES = 10_000
BOOTSTRAP_SEED = 2026


def parse_throttle_logs(log_path: Path) -> dict[str, float]:
    out: dict[str, float] = {}
    if not log_path.exists():
        return out
    text = log_path.read_text(encoding="utf-8", errors="ignore")
    for lvl in ("L1D", "L2C"):
        m = re.search(
            rf"\[P01_THROTTLE:{lvl}\]\s+mode=(\d+)\s+storage_bytes=(\d+)\s+epochs=(\d+)\s+avg_deg_cap=([0-9.eE+-]+)\s+issued=(\d+)\s+useful=(\d+)\s+late=(\d+)",
            text,
        )
        if m:
            out[f"{lvl}_avg_deg_cap"] = float(m.group(4))
            out[f"{lvl}_throttle_late"] = float(m.group(7))
    return out


def parse_json_stat(json_path: Path) -> dict[str, float]:
    with json_path.open("r", encoding="utf-8") as f:
        data = json.load(f)
    roi = data[0]["roi"]
    core = roi["cores"][0]
    insts = float(core["instructions"])
    cycles = float(core["cycles"])
    ipc = insts / cycles if cycles > 0 else 0.0

    dram = roi["DRAM"][0]
    dbus_busy = float(dram.get("DBUS BUSY CYCLES", 0.0))
    dbus_total = float(dram.get("DBUS TOTAL CYCLES", 0.0))
    dbus_ratio = float(dram.get("DBUS BUSY RATIO", dbus_busy / dbus_total if dbus_total > 0 else 0.0))
    avg_rq_occ = float(dram.get("AVG RQ OCCUPANCY", 0.0))

    l1d = roi["cpu0_L1D"]
    l2c = roi["cpu0_L2C"]
    llc = roi["LLC"]

    def pf_acc(cache_dict: dict) -> tuple[float, float, float, float]:
        iss = float(cache_dict.get("prefetch issued", 0.0))
        use = float(cache_dict.get("useful prefetch", 0.0))
        usel = float(cache_dict.get("useless prefetch", 0.0))
        acc = (use / iss) if iss > 0 else float("nan")
        return iss, use, usel, acc

    l1d_iss, l1d_use, l1d_usel, l1d_acc = pf_acc(l1d)
    l2c_iss, l2c_use, l2c_usel, l2c_acc = pf_acc(l2c)

    tot_iss = l1d_iss + l2c_iss
    tot_use = l1d_use + l2c_use
    tot_acc = (tot_use / tot_iss) if tot_iss > 0 else float("nan")

    llc_load_miss = float(llc["LOAD"]["miss"][0])
    llc_mpki = (1000.0 * llc_load_miss / insts) if insts > 0 else 0.0

    return {
        "instructions": insts,
        "cycles": cycles,
        "ipc": ipc,
        "dbus_busy_cycles": dbus_busy,
        "dbus_total_cycles": dbus_total,
        "dbus_busy_ratio": dbus_ratio,
        "avg_rq_occ": avg_rq_occ,
        "l1d_pf_issued": l1d_iss,
        "l1d_pf_useful": l1d_use,
        "l1d_pf_useless": l1d_usel,
        "l1d_pf_acc": l1d_acc,
        "l2c_pf_issued": l2c_iss,
        "l2c_pf_useful": l2c_use,
        "l2c_pf_useless": l2c_usel,
        "l2c_pf_acc": l2c_acc,
        "total_pf_acc": tot_acc,
        "llc_load_mpki": llc_mpki,
    }


def geomean_bootstrap_ci(values: np.ndarray, n_boot: int = BOOTSTRAP_RESAMPLES, seed: int = BOOTSTRAP_SEED) -> tuple[float, float, float]:
    vals = values[np.isfinite(values) & (values > 0)]
    n = len(vals)
    if n == 0:
        return float("nan"), float("nan"), float("nan")
    log_vals = np.log(vals)
    gmean = float(np.exp(np.mean(log_vals)))
    if n == 1:
        return gmean, gmean, gmean
    rng = np.random.default_rng(seed)
    idx = rng.integers(0, n, size=(n_boot, n))
    boot_gmeans = np.exp(np.mean(log_vals[idx], axis=1))
    ci_low, ci_high = np.percentile(boot_gmeans, [2.5, 97.5])
    return gmean, float(ci_low), float(ci_high)


def main() -> None:
    repo_root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description="Analyze P01 ChampSim results.")
    parser.add_argument("--raw-dir", type=Path, default=repo_root / "results" / "raw")
    parser.add_argument("--out-dir", type=Path, default=repo_root / "results")
    parser.add_argument("--reference-policy", default="baseline", help="Reference policy for speedup ratios.")
    args = parser.parse_args()

    meta_path = repo_root / "traces" / "traces_all_pilot.csv"
    with meta_path.open("r", encoding="utf-8") as f:
        trace_meta = {r["TraceName"]: r for r in csv.DictReader(f)}

    rows = []
    for json_path in sorted(args.raw_dir.rglob("*.json")):
        # Expected layout: raw/<split>/<bw>/<policy>/<trace>.json
        parts = json_path.relative_to(args.raw_dir).parts
        if len(parts) != 4:
            continue
        split, bw_str, policy, fname = parts
        trace_name = fname[:-5]
        if trace_name not in trace_meta:
            continue
        meta = trace_meta[trace_name]
        stats = parse_json_stat(json_path)
        stats.update(parse_throttle_logs(json_path.with_suffix(".log")))
        rows.append(
            {
                "split": split,
                "bw": int(bw_str),
                "policy": policy,
                "trace_name": trace_name,
                "suite": meta["CAT"],
                "subcat": meta["SUBCAT"],
                **stats,
            }
        )

    if not rows:
        print(f"No simulation JSON files found in {args.raw_dir}. Run simulations first.")
        return

    df = pd.DataFrame(rows)

    # Compute speedup relative to reference policy (e.g. baseline) at the same (split, bw, trace_name)
    ref_df = df[df["policy"] == args.reference_policy][["split", "bw", "trace_name", "ipc"]].rename(columns={"ipc": "ref_ipc"})
    df = df.merge(ref_df, on=["split", "bw", "trace_name"], how="left")
    df["speedup_vs_ref"] = df["ipc"] / df["ref_ipc"]

    # Also compute speedup vs nopref when available
    np_df = df[df["policy"] == "nopref"][["split", "bw", "trace_name", "ipc"]].rename(columns={"ipc": "nopref_ipc"})
    df = df.merge(np_df, on=["split", "bw", "trace_name"], how="left")
    df["speedup_vs_nopref"] = df["ipc"] / df["nopref_ipc"]

    args.out_dir.mkdir(parents=True, exist_ok=True)
    per_trace_csv = args.out_dir / "summary_per_trace.csv"
    df.to_csv(per_trace_csv, index=False)

    # Summary with 95% bootstrap CI per (split, bw, policy, suite) and Overall
    summary_rows = []
    for (split, bw, policy), grp in df.groupby(["split", "bw", "policy"]):
        for suite_label, sub in [(s, grp[grp["suite"] == s]) for s in SUITES] + [("Overall", grp)]:
            if sub.empty:
                continue
            gm_ref, lo_ref, hi_ref = geomean_bootstrap_ci(sub["speedup_vs_ref"].to_numpy(dtype=float))
            gm_np, lo_np, hi_np = geomean_bootstrap_ci(sub["speedup_vs_nopref"].to_numpy(dtype=float))
            summary_rows.append(
                {
                    "split": split,
                    "bw": bw,
                    "policy": policy,
                    "suite": suite_label,
                    "n_traces": len(sub),
                    "geomean_vs_baseline": gm_ref,
                    "ci95_low": lo_ref,
                    "ci95_high": hi_ref,
                    "pct_gain_vs_baseline": (gm_ref - 1.0) * 100.0 if not math.isnan(gm_ref) else float("nan"),
                    "geomean_vs_nopref": gm_np,
                    "nopref_ci95_low": lo_np,
                    "nopref_ci95_high": hi_np,
                    "mean_dbus_busy_ratio": float(sub["dbus_busy_ratio"].mean()),
                    "mean_avg_rq_occ": float(sub["avg_rq_occ"].mean()),
                    "mean_l1d_acc": float(sub["l1d_pf_acc"].mean()),
                    "mean_l2c_acc": float(sub["l2c_pf_acc"].mean()),
                    "mean_total_acc": float(sub["total_pf_acc"].mean()),
                    "mean_llc_mpki": float(sub["llc_load_mpki"].mean()),
                }
            )

    sum_df = pd.DataFrame(summary_rows)
    sum_csv = args.out_dir / "summary_geomean_ci.csv"
    sum_df.to_csv(sum_csv, index=False)
    print(f"Wrote {per_trace_csv} ({len(df)} rows) and {sum_csv} ({len(sum_df)} rows).")


if __name__ == "__main__":
    main()
