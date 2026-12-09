#!/usr/bin/env python3
"""Deterministic, stratified trace selector for ABL2 Project P01.

Selects 10 traces per DPC-4 suite (40 traces total: 5 train + 5 held-out per suite)
from DPC4/scripts/dpc.1c.csv and data/manifest.txt BEFORE running any simulations,
satisfying the ABL2 Rules for Honest Research.
"""

from __future__ import annotations

import collections
import csv
import os
from pathlib import Path

BASE_URL = "https://traces.rbera.com/dpc4"
SUITES = ["SPEC17", "AIML", "Graph", "Google"]
TRAIN_PER_SUITE = 5
HELDOUT_PER_SUITE = 5


def load_manifest(manifest_path: Path) -> dict[str, tuple[str, int, str]]:
    manifest: dict[str, tuple[str, int, str]] = {}
    with manifest_path.open("r", encoding="utf-8") as f:
        for line in f:
            if line.startswith("#") or line.startswith("path\t") or not line.strip():
                continue
            rel_path, size_bytes, size_human, *_ = line.rstrip("\n").split("\t")
            filename = rel_path.split("/")[-1]
            manifest[filename] = (rel_path, int(size_bytes), size_human)
    return manifest


def pick_stratified(rows: list[dict[str, str]], total_needed: int) -> list[dict[str, str]]:
    by_subcat: dict[str, list[dict[str, str]]] = collections.defaultdict(list)
    for r in rows:
        by_subcat[r["SUBCAT"]].append(r)

    for subcat in by_subcat:
        by_subcat[subcat].sort(key=lambda r: r["TraceName"])

    subcats = sorted(by_subcat.keys())
    selected: list[dict[str, str]] = []
    idx = {sc: 0 for sc in subcats}

    # Pick evenly spaced items within each subcategory across round-robin passes
    pass_num = 0
    while len(selected) < total_needed:
        added_in_pass = False
        for sc in subcats:
            if len(selected) >= total_needed:
                break
            items = by_subcat[sc]
            pos = idx[sc]
            if pos < len(items):
                # Deterministic stride across subcategory on first pass to avoid picking only ".1"
                step = max(1, len(items) // 3)
                pick_idx = (pos * step + pass_num) % len(items)
                candidate = items[pick_idx]
                while candidate in selected:
                    pick_idx = (pick_idx + 1) % len(items)
                    candidate = items[pick_idx]
                selected.append(candidate)
                idx[sc] += 1
                added_in_pass = True
        pass_num += 1
        if not added_in_pass:
            break

    return selected


def main() -> None:
    repo_root = Path(__file__).resolve().parent.parent
    dpc_csv = repo_root / "DPC4" / "scripts" / "dpc.1c.csv"
    manifest_path = repo_root / "data" / "manifest.txt"
    out_dir = repo_root / "traces"
    out_dir.mkdir(parents=True, exist_ok=True)

    manifest = load_manifest(manifest_path)
    with dpc_csv.open("r", encoding="utf-8") as f:
        all_rows = list(csv.DictReader(f))

    all_selected: list[dict[str, str]] = []
    train_rows: list[dict[str, str]] = []
    heldout_rows: list[dict[str, str]] = []

    for suite in SUITES:
        suite_rows = [r for r in all_rows if r["CAT"] == suite]
        picked = pick_stratified(suite_rows, TRAIN_PER_SUITE + HELDOUT_PER_SUITE)
        picked.sort(key=lambda r: (r["SUBCAT"], r["TraceName"]))

        # Deterministic alternating split after sorting by SUBCAT so both
        # train and held-out balance subcategories (e.g., SPECFP+SPECINT, GAP+GMS+Ligra).
        for i, row in enumerate(picked):
            fname = row["TracePath0"].split("/")[-1]
            if fname not in manifest:
                raise KeyError(f"Trace {fname} missing from manifest.txt")
            r2_path, size_bytes, size_human = manifest[fname]
            split = "train" if (i % 2 == 0) else "heldout"
            enriched = {
                "TraceName": row["TraceName"],
                "CAT": row["CAT"],
                "SUBCAT": row["SUBCAT"],
                "Split": split,
                "R2Path": r2_path,
                "SizeBytes": str(size_bytes),
                "SizeHuman": size_human,
                "URL": f"{BASE_URL}/{r2_path}",
            }
            all_selected.append(enriched)
            if split == "train":
                train_rows.append(enriched)
            else:
                heldout_rows.append(enriched)

    fieldnames = ["TraceName", "CAT", "SUBCAT", "Split", "R2Path", "SizeBytes", "SizeHuman", "URL"]

    def write_csv(path: Path, data: list[dict[str, str]]) -> None:
        with path.open("w", newline="", encoding="utf-8") as f:
            writer = csv.DictWriter(f, fieldnames=fieldnames)
            writer.writeheader()
            writer.writerows(data)

    write_csv(out_dir / "traces_all_pilot.csv", all_selected)
    write_csv(out_dir / "traces_train.csv", train_rows)
    write_csv(out_dir / "traces_heldout.csv", heldout_rows)

    with (out_dir / "urls_train.txt").open("w", encoding="utf-8", newline="\n") as f:
        for r in train_rows:
            f.write(r["URL"] + "\n")

    with (out_dir / "urls_all.txt").open("w", encoding="utf-8", newline="\n") as f:
        for r in all_selected:
            f.write(r["URL"] + "\n")

    total_gb = sum(int(r["SizeBytes"]) for r in all_selected) / (1024 ** 3)
    train_gb = sum(int(r["SizeBytes"]) for r in train_rows) / (1024 ** 3)
    heldout_gb = sum(int(r["SizeBytes"]) for r in heldout_rows) / (1024 ** 3)

    print(f"Selected {len(all_selected)} traces ({len(train_rows)} train, {len(heldout_rows)} held-out)")
    print(f"Total size: {total_gb:.2f} GiB (train={train_gb:.2f} GiB, heldout={heldout_gb:.2f} GiB)")
    for suite in SUITES:
        tr = [r for r in train_rows if r["CAT"] == suite]
        ho = [r for r in heldout_rows if r["CAT"] == suite]
        print(f"  {suite}: train={[r['SUBCAT'] for r in tr]} | heldout={[r['SUBCAT'] for r in ho]}")


if __name__ == "__main__":
    main()
