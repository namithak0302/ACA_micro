#!/usr/bin/env python3
"""Run ChampSim P01 experiments over the fixed trace split and log all runs."""

from __future__ import annotations

import argparse
import csv
import os
import subprocess
import time
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path


def default_trace_dir() -> Path:
    env_dir = os.environ.get("TRACE_DIR")
    if env_dir:
        return Path(env_dir)
    if os.name == "nt":
        return Path("C:/champsim_traces/dpc4")
    return Path.home() / "champsim_traces" / "dpc4"


def run_one(
    bin_path: Path,
    trace_path: Path,
    json_out: Path,
    log_out: Path,
    warmup: int,
    sim: int,
) -> dict[str, str]:
    json_out.parent.mkdir(parents=True, exist_ok=True)
    log_out.parent.mkdir(parents=True, exist_ok=True)

    if json_out.exists() and json_out.stat().st_size > 0:
        return {"binary": bin_path.name, "trace": trace_path.name, "status": "skipped_existing", "elapsed_s": "0.0"}

    cmd = [
        str(bin_path),
        "--hide-heartbeat",
        "--warmup-instructions",
        str(warmup),
        "--simulation-instructions",
        str(sim),
        "--json",
        str(json_out),
        str(trace_path),
    ]
    t0 = time.monotonic()
    proc = subprocess.run(cmd, capture_output=True, text=True, check=False)
    elapsed = time.monotonic() - t0

    with log_out.open("w", encoding="utf-8") as f:
        f.write(f"$ {' '.join(cmd)}\n")
        f.write(proc.stdout)
        if proc.stderr:
            f.write("\n--- STDERR ---\n")
            f.write(proc.stderr)

    status = "ok" if proc.returncode == 0 else f"failed_{proc.returncode}"
    return {"binary": bin_path.name, "trace": trace_path.name, "status": status, "elapsed_s": f"{elapsed:.2f}"}


def main() -> None:
    repo_root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description="Run P01 ChampSim sweep.")
    parser.add_argument("--split", choices=["train", "heldout", "all"], default="heldout")
    parser.add_argument("--bw", nargs="+", type=int, default=[800, 1600, 3200, 4800])
    parser.add_argument(
        "--policies",
        nargs="+",
        default=["nopref", "baseline", "cap1", "cap2", "fdp", "ba_throttle", "ba_qonly", "ba_acconly"],
    )
    parser.add_argument("--warmup", type=int, default=50_000_000, help="Warmup instructions (DPC-4 default full: 50M-200M).")
    parser.add_argument("--sim", type=int, default=200_000_000, help="Simulation instructions (DPC-4 traces >= 250M total).")
    parser.add_argument("--fast-dev", action="store_true", help="Short development window: 10M warmup + 40M sim.")
    parser.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 4) // 2))
    parser.add_argument("--trace-dir", type=Path, default=default_trace_dir())
    parser.add_argument("--suite", choices=["SPEC17", "AIML", "Graph", "Google", "all"], default="all")
    args = parser.parse_args()

    if args.fast_dev:
        args.warmup = 10_000_000
        args.sim = 40_000_000

    csv_map = {
        "train": repo_root / "traces" / "traces_train.csv",
        "heldout": repo_root / "traces" / "traces_heldout.csv",
        "all": repo_root / "traces" / "traces_all_pilot.csv",
    }
    with csv_map[args.split].open("r", encoding="utf-8") as f:
        traces = list(csv.DictReader(f))
    if args.suite != "all":
        traces = [t for t in traces if t["CAT"] == args.suite]

    bin_dir = repo_root / "ChampSim" / "bin"
    raw_dir = repo_root / "results" / "raw"
    log_csv = repo_root / "logs" / "run_log.csv"
    log_csv.parent.mkdir(parents=True, exist_ok=True)

    tasks = []
    for bw in args.bw:
        for pol in args.policies:
            exe_name = f"1C.{bw}.{pol}"
            bin_path = bin_dir / exe_name
            if not bin_path.exists():
                print(f"[warn] Missing binary {bin_path}; skipping {exe_name}.")
                continue
            for tr in traces:
                trace_path = args.trace_dir / tr["R2Path"]
                if not trace_path.exists():
                    print(f"[warn] Missing trace {trace_path}; skipping.")
                    continue
                json_out = raw_dir / tr["Split"] / str(bw) / pol / f"{tr['TraceName']}.json"
                log_out = raw_dir / tr["Split"] / str(bw) / pol / f"{tr['TraceName']}.log"
                tasks.append((bin_path, trace_path, json_out, log_out, tr["Split"], bw, pol, tr["TraceName"]))

    print(f"Dispatching {len(tasks)} simulations across {args.jobs} worker(s) (warmup={args.warmup:,}, sim={args.sim:,})...")
    records = []
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        fut_map = {
            pool.submit(run_one, b, t, j, l, args.warmup, args.sim): (sp, bw, pol, tn)
            for (b, t, j, l, sp, bw, pol, tn) in tasks
        }
        for fut in as_completed(fut_map):
            sp, bw, pol, tn = fut_map[fut]
            res = fut.result()
            res.update({"split": sp, "bw": str(bw), "policy": pol, "trace_name": tn, "warmup": str(args.warmup), "sim": str(args.sim)})
            records.append(res)
            print(f"  [{res['status']}] {sp} | {bw} MTPS | {pol} | {tn} ({res['elapsed_s']}s)")

    write_header = not log_csv.exists()
    with log_csv.open("a", newline="", encoding="utf-8") as f:
        fields = ["split", "bw", "policy", "trace_name", "binary", "trace", "warmup", "sim", "status", "elapsed_s"]
        w = csv.DictWriter(f, fieldnames=fields)
        if write_header:
            w.writeheader()
        w.writerows(records)


if __name__ == "__main__":
    main()
