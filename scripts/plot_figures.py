#!/usr/bin/env python3
"""Regenerate all P01 publication figures from results/summary_geomean_ci.csv."""

from __future__ import annotations

import argparse
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import pandas as pd

SUITES = ["SPEC17", "AIML", "Graph", "Google", "Overall"]
BWS = [800, 1600, 3200, 4800]


def save_fig(fig: plt.Figure, out_dir: Path, stem: str) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    for ext in ("png", "pdf"):
        fig.savefig(out_dir / f"{stem}.{ext}", dpi=300, bbox_inches="tight")
    plt.close(fig)


def plot_bw_sweep_baseline(df: pd.DataFrame, out_dir: Path, split: str) -> None:
    sub = df[(df["split"] == split) & (df["policy"] == "baseline")]
    if sub.empty:
        return
    fig, axes = plt.subplots(1, 3, figsize=(13.5, 4.0))
    for suite in SUITES:
        s = sub[sub["suite"] == suite].sort_values("bw")
        if s.empty:
            continue
        axes[0].plot(s["bw"], (s["geomean_vs_nopref"] - 1.0) * 100.0, marker="o", label=suite)
        axes[1].plot(s["bw"], s["mean_dbus_busy_ratio"] * 100.0, marker="s", label=suite)
        axes[2].plot(s["bw"], s["mean_total_acc"] * 100.0, marker="^", label=suite)

    axes[0].set_title(f"Baseline Speedup vs No-Prefetch ({split})")
    axes[0].set_ylabel("Speedup over No-Prefetch (%)")
    axes[1].set_title(f"DRAM Data Bus Busy Time ({split})")
    axes[1].set_ylabel("DRAM Bus Busy (%)")
    axes[2].set_title(f"Combined Prefetch Accuracy ({split})")
    axes[2].set_ylabel("Prefetch Accuracy (%)")

    for ax in axes:
        ax.set_xlabel("DRAM Data Rate (MTPS)")
        ax.set_xticks(BWS)
        ax.grid(True, linestyle="--", alpha=0.4)
    axes[0].legend(fontsize=8)
    fig.suptitle(f"Figure 1: DPC-4 Baseline (Berti+Pythia) Bandwidth Sweep [n={int(sub[sub['suite']=='Overall']['n_traces'].max())} {split} traces]", y=1.03)
    save_fig(fig, out_dir, "fig1_bw_sweep_baseline")


def plot_policy_comparison_800(df: pd.DataFrame, out_dir: Path, split: str) -> None:
    policies = ["cap1", "cap2", "fdp", "ba_throttle"]
    sub = df[(df["split"] == split) & (df["bw"] == 800) & (df["policy"].isin(policies))]
    if sub.empty:
        return

    fig, ax = plt.subplots(figsize=(9.5, 4.4))
    x = np.arange(len(SUITES))
    width = 0.19
    for idx, pol in enumerate(policies):
        p = sub[sub["policy"] == pol].set_index("suite").reindex(SUITES)
        vals = (p["geomean_vs_baseline"] - 1.0) * 100.0
        err_lo = (p["geomean_vs_baseline"] - p["ci95_low"]) * 100.0
        err_hi = (p["ci95_high"] - p["geomean_vs_baseline"]) * 100.0
        ax.bar(x + (idx - 1.5) * width, vals, width, yerr=[err_lo.fillna(0), err_hi.fillna(0)], capsize=3, label=pol)

    ax.axhline(0.0, color="black", linewidth=0.9)
    ax.set_xticks(x)
    ax.set_xticklabels(SUITES)
    ax.set_ylabel("Speedup vs Unthrottled Baseline (%)")
    ax.set_title(f"Figure 2: LimitBW (800 MTPS) Speedup with 95% Bootstrap CI ({split} split)")
    ax.grid(True, axis="y", linestyle="--", alpha=0.4)
    ax.legend()
    save_fig(fig, out_dir, "fig2_policy_comparison_800mtps")


def plot_bw_sweep_policies(df: pd.DataFrame, out_dir: Path, split: str) -> None:
    policies = ["baseline", "cap2", "fdp", "ba_throttle"]
    sub = df[(df["split"] == split) & (df["suite"] == "Overall") & (df["policy"].isin(policies))]
    if sub.empty:
        return
    fig, ax = plt.subplots(figsize=(7.5, 4.2))
    for pol in policies:
        p = sub[sub["policy"] == pol].sort_values("bw")
        if p.empty:
            continue
        vals = (p["geomean_vs_baseline"] - 1.0) * 100.0
        lo = (p["geomean_vs_baseline"] - p["ci95_low"]) * 100.0
        hi = (p["ci95_high"] - p["geomean_vs_baseline"]) * 100.0
        ax.errorbar(p["bw"], vals, yerr=[lo.fillna(0), hi.fillna(0)], marker="o", capsize=4, label=pol)

    ax.axhline(0.0, color="black", linewidth=0.8)
    ax.set_xticks(BWS)
    ax.set_xlabel("DRAM Data Rate (MTPS)")
    ax.set_ylabel("Overall Geomean Speedup vs Baseline (%)")
    ax.set_title(f"Figure 3: Overall Speedup Across Bandwidth Sweep ({split} split, 95% CI)")
    ax.grid(True, linestyle="--", alpha=0.4)
    ax.legend()
    save_fig(fig, out_dir, "fig3_bw_sweep_policies")


def plot_signal_ablation(df: pd.DataFrame, out_dir: Path, split: str) -> None:
    policies = ["ba_throttle", "ba_qonly", "ba_acconly", "fdp"]
    sub = df[(df["split"] == split) & (df["bw"] == 800) & (df["policy"].isin(policies))]
    if sub.empty:
        return
    fig, ax = plt.subplots(figsize=(9.5, 4.4))
    x = np.arange(len(SUITES))
    width = 0.19
    for idx, pol in enumerate(policies):
        p = sub[sub["policy"] == pol].set_index("suite").reindex(SUITES)
        vals = (p["geomean_vs_baseline"] - 1.0) * 100.0
        err_lo = (p["geomean_vs_baseline"] - p["ci95_low"]) * 100.0
        err_hi = (p["ci95_high"] - p["geomean_vs_baseline"]) * 100.0
        ax.bar(x + (idx - 1.5) * width, vals, width, yerr=[err_lo.fillna(0), err_hi.fillna(0)], capsize=3, label=pol)

    ax.axhline(0.0, color="black", linewidth=0.9)
    ax.set_xticks(x)
    ax.set_xticklabels(SUITES)
    ax.set_ylabel("Speedup vs Unthrottled Baseline (%)")
    ax.set_title(f"Figure 4: Throttling Signal Ablation at 800 MTPS ({split} split, 95% CI)")
    ax.grid(True, axis="y", linestyle="--", alpha=0.4)
    ax.legend()
    save_fig(fig, out_dir, "fig4_signal_ablation")


def plot_train_vs_heldout(df: pd.DataFrame, out_dir: Path) -> None:
    sub = df[(df["bw"] == 800) & (df["policy"] == "ba_throttle")]
    if sub.empty or len(sub["split"].unique()) < 2:
        return
    fig, ax = plt.subplots(figsize=(8.0, 4.2))
    x = np.arange(len(SUITES))
    width = 0.35
    for idx, sp in enumerate(["train", "heldout"]):
        s = sub[sub["split"] == sp].set_index("suite").reindex(SUITES)
        vals = (s["geomean_vs_baseline"] - 1.0) * 100.0
        lo = (s["geomean_vs_baseline"] - s["ci95_low"]) * 100.0
        hi = (s["ci95_high"] - s["geomean_vs_baseline"]) * 100.0
        ax.bar(x + (idx - 0.5) * width, vals, width, yerr=[lo.fillna(0), hi.fillna(0)], capsize=3, label=sp)
    ax.axhline(0.0, color="black", linewidth=0.9)
    ax.set_xticks(x)
    ax.set_xticklabels(SUITES)
    ax.set_ylabel("Speedup vs Baseline (%)")
    ax.set_title("Figure 5: Train vs Held-Out Generalization at 800 MTPS (ba_throttle)")
    ax.grid(True, axis="y", linestyle="--", alpha=0.4)
    ax.legend()
    save_fig(fig, out_dir, "fig5_train_vs_heldout")


def main() -> None:
    repo_root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description="Plot P01 figures from summary CSV.")
    parser.add_argument("--summary-csv", type=Path, default=repo_root / "results" / "summary_geomean_ci.csv")
    parser.add_argument("--out-dir", type=Path, default=repo_root / "figures")
    parser.add_argument("--split", choices=["heldout", "train"], default="heldout")
    args = parser.parse_args()

    if not args.summary_csv.exists():
        print(f"Summary CSV not found at {args.summary_csv}. Run analyze_results.py after simulations.")
        return

    df = pd.read_csv(args.summary_csv)
    plot_bw_sweep_baseline(df, args.out_dir, args.split)
    plot_policy_comparison_800(df, args.out_dir, args.split)
    plot_bw_sweep_policies(df, args.out_dir, args.split)
    plot_signal_ablation(df, args.out_dir, args.split)
    plot_train_vs_heldout(df, args.out_dir)
    print(f"Figures saved to {args.out_dir}")


if __name__ == "__main__":
    main()
