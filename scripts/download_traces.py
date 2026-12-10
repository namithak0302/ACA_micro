#!/usr/bin/env python3
"""Download fixed P01 pilot traces from the DPC-4 R2 bucket with disk-space check & resume."""

from __future__ import annotations

import argparse
import csv
import os
import shutil
import sys
import urllib.request
from pathlib import Path


def default_trace_dir() -> Path:
    env_dir = os.environ.get("TRACE_DIR")
    if env_dir:
        return Path(env_dir)
    if os.name == "nt":
        return Path("C:/champsim_traces/dpc4")
    return Path.home() / "champsim_traces" / "dpc4"


def download_file(url: str, dest: Path, expected_bytes: int) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.exists() and dest.stat().st_size == expected_bytes:
        print(f"  [skip] {dest.name} ({expected_bytes / (1024**2):.1f} MiB complete)")
        return

    existing = dest.stat().st_size if dest.exists() else 0
    if existing > expected_bytes:
        dest.unlink()
        existing = 0

    req = urllib.request.Request(url, headers={"User-Agent": "curl/8.5.0"})
    if existing > 0:
        req.add_header("Range", f"bytes={existing}-")

    print(f"  [get ] {dest.name} (resume={existing / (1024**2):.1f} / {expected_bytes / (1024**2):.1f} MiB)")
    with urllib.request.urlopen(req, timeout=60) as resp:
        mode = "ab" if existing > 0 and resp.status == 206 else "wb"
        if mode == "wb":
            existing = 0
        with dest.open(mode) as out:
            downloaded = existing
            while True:
                chunk = resp.read(1024 * 1024)
                if not chunk:
                    break
                out.write(chunk)
                downloaded += len(chunk)
                pct = 100.0 * downloaded / expected_bytes if expected_bytes else 0.0
                print(f"\r         {downloaded / (1024**2):7.1f} / {expected_bytes / (1024**2):7.1f} MiB ({pct:5.1f}%)", end="", flush=True)
    print()


def main() -> None:
    repo_root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description="Download P01 DPC-4 pilot traces.")
    parser.add_argument("--split", choices=["train", "heldout", "all"], default="train", help="Which fixed split to download.")
    parser.add_argument("--trace-dir", type=Path, default=default_trace_dir(), help="Target directory outside OneDrive.")
    parser.add_argument("--suite", choices=["SPEC17", "AIML", "Graph", "Google", "all"], default="all", help="Optional single-suite filter.")
    parser.add_argument("--dry-run", action="store_true", help="Print sizes and disk check without downloading.")
    args = parser.parse_args()

    csv_map = {
        "train": repo_root / "traces" / "traces_train.csv",
        "heldout": repo_root / "traces" / "traces_heldout.csv",
        "all": repo_root / "traces" / "traces_all_pilot.csv",
    }
    with csv_map[args.split].open("r", encoding="utf-8") as f:
        rows = list(csv.DictReader(f))

    if args.suite != "all":
        rows = [r for r in rows if r["CAT"] == args.suite]

    args.trace_dir.mkdir(parents=True, exist_ok=True)
    total_bytes = sum(int(r["SizeBytes"]) for r in rows)
    missing_bytes = sum(
        max(0, int(r["SizeBytes"]) - ((args.trace_dir / r["R2Path"]).stat().st_size if (args.trace_dir / r["R2Path"]).exists() else 0))
        for r in rows
    )
    free_bytes = shutil.disk_usage(args.trace_dir).free

    print(f"Target trace directory: {args.trace_dir}")
    print(f"Selected {len(rows)} trace(s) ({args.split}, suite={args.suite}): total={total_bytes / (1024**3):.2f} GiB, remaining={missing_bytes / (1024**3):.2f} GiB")
    print(f"Free disk space: {free_bytes / (1024**3):.2f} GiB")

    if free_bytes < missing_bytes + 5 * (1024**3):
        print("ERROR: Insufficient disk space (require at least 5 GiB margin).", file=sys.stderr)
        sys.exit(1)

    if args.dry_run:
        return

    for r in rows:
        download_file(r["URL"], args.trace_dir / r["R2Path"], int(r["SizeBytes"]))


if __name__ == "__main__":
    main()
