from __future__ import annotations

import csv
import importlib.util
import json
import subprocess
import sys
from pathlib import Path

import pytest

REPO_ROOT = Path(__file__).resolve().parent.parent


def test_trace_split_is_disjoint_and_balanced() -> None:
    train_rows = list(csv.DictReader((REPO_ROOT / "traces" / "traces_train.csv").open(encoding="utf-8")))
    held_rows = list(csv.DictReader((REPO_ROOT / "traces" / "traces_heldout.csv").open(encoding="utf-8")))
    all_rows = list(csv.DictReader((REPO_ROOT / "traces" / "traces_all_pilot.csv").open(encoding="utf-8")))

    assert len(train_rows) == 20
    assert len(held_rows) == 20
    assert len(all_rows) == 40

    train_names = {r["TraceName"] for r in train_rows}
    held_names = {r["TraceName"] for r in held_rows}
    assert train_names.isdisjoint(held_names)

    for suite in ("SPEC17", "AIML", "Graph", "Google"):
        assert sum(1 for r in train_rows if r["CAT"] == suite) == 5
        assert sum(1 for r in held_rows if r["CAT"] == suite) == 5


def test_generated_configs_and_wrappers() -> None:
    bws = [800, 1600, 3200, 4800]
    policies = ["nopref", "baseline", "cap1", "cap2", "fdp", "ba_throttle", "ba_qonly", "ba_acconly"]
    expected_cas = {800: 6, 1600: 12, 3200: 24, 4800: 36}

    for bw in bws:
        for pol in policies:
            cfg_path = REPO_ROOT / "configs" / f"1C.{bw}.{pol}.json"
            assert cfg_path.exists(), f"Missing {cfg_path}"
            cfg = json.loads(cfg_path.read_text(encoding="utf-8"))
            assert cfg["executable_name"] == f"1C.{bw}.{pol}"
            assert cfg["physical_memory"]["data_rate"] == bw
            assert cfg["physical_memory"]["tCAS"] == expected_cas[bw]

    for suffix in ("ba", "fdp", "cap1", "cap2", "qonly", "acconly"):
        b_cc = REPO_ROOT / "prefetcher" / f"berti_{suffix}" / f"berti_{suffix}.cc"
        p_cc = REPO_ROOT / "prefetcher" / f"pythia_{suffix}" / f"pythia_{suffix}.cc"
        assert f"P01_BERTI_CLASS berti_{suffix}" in b_cc.read_text(encoding="utf-8")
        assert f"P01_PYTHIA_CLASS pythia_{suffix}" in p_cc.read_text(encoding="utf-8")


def test_storage_budget_compliance() -> None:
    proc = subprocess.run([sys.executable, str(REPO_ROOT / "scripts" / "storage_budget.py")], capture_output=True, text=True, check=True)
    assert "<= 32.00 KiB: True" in proc.stdout
    assert "<= 2.000 KiB (2048 B): True" in proc.stdout


def _generate_synthetic_raw(raw_dir: Path) -> None:
    train_rows = list(csv.DictReader((REPO_ROOT / "traces" / "traces_train.csv").open(encoding="utf-8")))
    held_rows = list(csv.DictReader((REPO_ROOT / "traces" / "traces_heldout.csv").open(encoding="utf-8")))

    def make_champsim_json(ipc: float, dbus_ratio: float, acc: float) -> list[dict]:
        insts = 100_000_000
        cycles = int(insts / ipc)
        issued = 10_000
        useful = int(issued * acc)
        return [
            {
                "name": "Simulation",
                "traces": ["test.trace.gz"],
                "roi": {
                    "cores": [{"instructions": insts, "cycles": cycles}],
                    "DRAM": [
                        {
                            "DBUS BUSY CYCLES": int(10_000 * dbus_ratio),
                            "DBUS TOTAL CYCLES": 10_000,
                            "DBUS BUSY RATIO": dbus_ratio,
                            "AVG RQ OCCUPANCY": 12.0 * dbus_ratio,
                        }
                    ],
                    "cpu0_L1D": {"prefetch issued": issued, "useful prefetch": useful, "useless prefetch": issued - useful},
                    "cpu0_L2C": {"prefetch issued": issued, "useful prefetch": useful, "useless prefetch": issued - useful},
                    "LLC": {"LOAD": {"miss": [50_000]}},
                },
            }
        ]

    policies = ["nopref", "baseline", "cap1", "cap2", "fdp", "ba_throttle", "ba_qonly", "ba_acconly"]
    for split, rows in [("train", train_rows), ("heldout", held_rows)]:
        for bw in (800, 1600, 3200, 4800):
            for pol in policies:
                for idx, tr in enumerate(rows):
                    p = raw_dir / split / str(bw) / pol / f"{tr['TraceName']}.json"
                    p.parent.mkdir(parents=True, exist_ok=True)
                    base_ipc = 1.0 + 0.05 * (idx % 4)
                    mult = 0.95 if pol == "nopref" else (1.03 if pol == "ba_throttle" else 1.0)
                    p.write_text(json.dumps(make_champsim_json(base_ipc * mult, 0.7 if bw == 800 else 0.2, 0.65)), encoding="utf-8")


def test_analyze_on_synthetic_fixtures(tmp_path: Path) -> None:
    raw_dir = tmp_path / "raw"
    out_dir = tmp_path / "out"
    _generate_synthetic_raw(raw_dir)

    subprocess.run(
        [sys.executable, str(REPO_ROOT / "scripts" / "analyze_results.py"), "--raw-dir", str(raw_dir), "--out-dir", str(out_dir)],
        check=True,
    )
    assert (out_dir / "summary_geomean_ci.csv").exists()
    assert (out_dir / "summary_per_trace.csv").exists()


def test_plot_on_synthetic_fixtures(tmp_path: Path) -> None:
    if importlib.util.find_spec("matplotlib") is None:
        pytest.skip("matplotlib not installed in host Python (installed inside Docker image)")

    raw_dir = tmp_path / "raw"
    out_dir = tmp_path / "out"
    fig_dir = tmp_path / "figs"
    _generate_synthetic_raw(raw_dir)

    subprocess.run(
        [sys.executable, str(REPO_ROOT / "scripts" / "analyze_results.py"), "--raw-dir", str(raw_dir), "--out-dir", str(out_dir)],
        check=True,
    )
    sum_csv = out_dir / "summary_geomean_ci.csv"
    subprocess.run(
        [sys.executable, str(REPO_ROOT / "scripts" / "plot_figures.py"), "--summary-csv", str(sum_csv), "--out-dir", str(fig_dir), "--split", "heldout"],
        check=True,
    )
    for stem in (
        "fig1_bw_sweep_baseline",
        "fig2_policy_comparison_800mtps",
        "fig3_bw_sweep_policies",
        "fig4_signal_ablation",
        "fig5_train_vs_heldout",
    ):
        assert (fig_dir / f"{stem}.png").exists()
        assert (fig_dir / f"{stem}.pdf").exists()
