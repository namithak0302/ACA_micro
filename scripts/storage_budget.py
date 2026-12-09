#!/usr/bin/env python3
"""Exact byte-by-byte hardware storage budget calculator for P01 (DPC-4 & 2 KB throttle limit)."""

from __future__ import annotations

import csv
import math
from pathlib import Path


def ceil_div(bits: int, denom: int = 8) -> int:
    return (bits + denom - 1) // denom


def main() -> None:
    repo_root = Path(__file__).resolve().parent.parent
    out_dir = repo_root / "results"
    out_dir.mkdir(parents=True, exist_ok=True)

    # Exact baseline Berti structures from ChampSim/prefetcher/berti/berti.h & berti_params.h
    # Current pages table: 63 entries * (52+10+64+6 + 10*7 + 10*6 + 6 + 6) = 63 * 274 bits
    berti_current_bits = 63 * (52 + 10 + 64 + 6 + 10 * 7 + 10 * 6 + 6 + 6)
    # Prev requests table: 1024 entries * (6 + 6 + 16) = 1024 * 28 bits + 10-bit head
    berti_prev_req_bits = 1024 * (6 + 6 + 16) + 10
    # Prev prefetches table: 512 entries * (6 + 6 + 16 + 1) = 512 * 29 bits + 9-bit head
    berti_prev_pref_bits = 512 * (6 + 6 + 16 + 1) + 9
    # Record pages table: 1407 entries * (32 + 64 + 6 + 7 + 10) = 1407 * 119 bits
    berti_record_bits = 1407 * (32 + 64 + 6 + 7 + 10)
    # IP table: 1024 entries * 11 bits
    berti_ip_bits = 1024 * 11

    # Exact P01 ThrottleController per level (from prefetcher/common/p01_throttle.h)
    # Inflight lateness filter: 64 entries * (23-bit tag + 1-bit valid) = 1536 bits = 192 B
    # Epoch & EWMA state: last_epoch_insts(64b) + 6x32b counters(192b) + 3x16b EWMAs(48b) + deg_cap(8b) + fdp_level(4b) + hyst(4b) = 320 bits = 40 B
    throttle_inflight_bits = 64 * 24
    throttle_scalar_bits = 64 + 6 * 32 + 3 * 16 + 8 + 4 + 4

    rows = [
        ("L1D Baseline", "Berti Current Pages Table (63 entries)", berti_current_bits, ceil_div(berti_current_bits)),
        ("L1D Baseline", "Berti Prev Requests Table (1024 entries)", berti_prev_req_bits, ceil_div(berti_prev_req_bits)),
        ("L1D Baseline", "Berti Prev Prefetches Table (512 entries)", berti_prev_pref_bits, ceil_div(berti_prev_pref_bits)),
        ("L1D Baseline", "Berti Record Pages Table (1407 entries)", berti_record_bits, ceil_div(berti_record_bits)),
        ("L1D Baseline", "Berti IP Table (1024 entries)", berti_ip_bits, ceil_div(berti_ip_bits)),
        ("L1D P01 Throttle", "Inflight Prefetch Lateness Table (64 x 24b)", throttle_inflight_bits, ceil_div(throttle_inflight_bits)),
        ("L1D P01 Throttle", "Epoch Counters, EWMAs & Degree Cap", throttle_scalar_bits, ceil_div(throttle_scalar_bits)),
        ("L2C P01 Throttle", "Inflight Prefetch Lateness Table (64 x 24b)", throttle_inflight_bits, ceil_div(throttle_inflight_bits)),
        ("L2C P01 Throttle", "Epoch Counters, EWMAs & Degree Cap", throttle_scalar_bits, ceil_div(throttle_scalar_bits)),
    ]

    csv_path = out_dir / "storage_budget.csv"
    with csv_path.open("w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["Component", "Structure", "Bits", "Bytes"])
        w.writerows(rows)

    l1d_base_b = sum(r[3] for r in rows if r[0] == "L1D Baseline")
    l1d_thr_b = sum(r[3] for r in rows if r[0] == "L1D P01 Throttle")
    l2c_thr_b = sum(r[3] for r in rows if r[0] == "L2C P01 Throttle")
    total_thr_b = l1d_thr_b + l2c_thr_b

    print("=== P01 Storage Budget Accounting ===")
    print(f"L1D Berti Baseline: {l1d_base_b} B ({l1d_base_b / 1024:.2f} KiB) [DPC-4 L1D limit: 32 KiB]")
    print(f"L1D P01 Throttle  : {l1d_thr_b} B ({l1d_thr_b / 1024:.3f} KiB)")
    print(f"L1D Total         : {l1d_base_b + l1d_thr_b} B ({(l1d_base_b + l1d_thr_b) / 1024:.2f} KiB) <= 32.00 KiB: {(l1d_base_b + l1d_thr_b) <= 32768}")
    print(f"L2C P01 Throttle  : {l2c_thr_b} B ({l2c_thr_b / 1024:.3f} KiB)")
    print(f"Combined Throttle : {total_thr_b} B ({total_thr_b / 1024:.3f} KiB) <= 2.000 KiB (2048 B): {total_thr_b <= 2048}")
    print(f"Saved table to {csv_path}")


if __name__ == "__main__":
    main()
