#!/usr/bin/env python3
"""Generate thin C++ prefetcher wrappers and all DPC-4 bandwidth-sweep JSON configs."""

from __future__ import annotations

import copy
import json
from pathlib import Path

BW_PROFILES = {
    800: {"tCAS": 6, "tRCD": 6, "tRP": 6, "tRAS": 13},
    1600: {"tCAS": 12, "tRCD": 12, "tRP": 12, "tRAS": 26},
    3200: {"tCAS": 24, "tRCD": 24, "tRP": 24, "tRAS": 52},
    4800: {"tCAS": 36, "tRCD": 36, "tRP": 36, "tRAS": 78},
}

POLICIES = {
    "nopref": ("no", "no"),
    "baseline": ("berti", "pythia"),
    "cap1": ("berti_cap1", "pythia_cap1"),
    "cap2": ("berti_cap2", "pythia_cap2"),
    "fdp": ("berti_fdp", "pythia_fdp"),
    "ba_throttle": ("berti_ba", "pythia_ba"),
    "ba_qonly": ("berti_qonly", "pythia_qonly"),
    "ba_acconly": ("berti_acconly", "pythia_acconly"),
}

WRAPPER_SPECS = [
    ("ba", "p01::ThrottleMode::BA_ADAPTIVE", 4, 6),
    ("fdp", "p01::ThrottleMode::FDP", 4, 6),
    ("cap1", "p01::ThrottleMode::FIXED_CAP", 1, 1),
    ("cap2", "p01::ThrottleMode::FIXED_CAP", 2, 2),
    ("qonly", "p01::ThrottleMode::BA_QUEUE_ONLY", 4, 6),
    ("acconly", "p01::ThrottleMode::BA_ACC_ONLY", 4, 6),
]

EPOCH_INSTS = 250000


def main() -> None:
    repo_root = Path(__file__).resolve().parent.parent
    base_cfg_path = repo_root / "ChampSim" / "dpc4" / "1C.fullBW.baseline.json"
    with base_cfg_path.open("r", encoding="utf-8") as f:
        base_cfg = json.load(f)

    # 1. Generate thin prefetcher module wrappers (.h for cache_modules.h + .cc for Makefile)
    pref_dir = repo_root / "prefetcher"
    for suffix, mode_enum, berti_cap, pythia_cap in WRAPPER_SPECS:
        b_dir = pref_dir / f"berti_{suffix}"
        b_dir.mkdir(parents=True, exist_ok=True)
        b_h = (
            f"#pragma once\n"
            f"#define P01_BERTI_CLASS berti_{suffix}\n"
            f"#define P01_BERTI_MODE {mode_enum}\n"
            f"#define P01_BERTI_FIXED_CAP {berti_cap}\n"
            f"#define P01_BERTI_EPOCH_INSTS {EPOCH_INSTS}\n"
            '#include "../berti_p01/berti_p01_impl.hpp"\n'
        )
        (b_dir / f"berti_{suffix}.h").write_text(b_h, encoding="utf-8")
        (b_dir / f"berti_{suffix}.cc").write_text(f'#include "berti_{suffix}.h"\n', encoding="utf-8")

        p_dir = pref_dir / f"pythia_{suffix}"
        p_dir.mkdir(parents=True, exist_ok=True)
        p_h = (
            f"#pragma once\n"
            f"#define P01_PYTHIA_CLASS pythia_{suffix}\n"
            f"#define P01_PYTHIA_MODE {mode_enum}\n"
            f"#define P01_PYTHIA_FIXED_CAP {pythia_cap}\n"
            f"#define P01_PYTHIA_EPOCH_INSTS {EPOCH_INSTS}\n"
            '#include "../pythia_p01/pythia_p01_impl.hpp"\n'
        )
        (p_dir / f"pythia_{suffix}.h").write_text(p_h, encoding="utf-8")
        (p_dir / f"pythia_{suffix}.cc").write_text(f'#include "pythia_{suffix}.h"\n', encoding="utf-8")

    # 2. Generate 32 JSON configs (4 bandwidths x 8 policies)
    cfg_dir = repo_root / "configs"
    cfg_dir.mkdir(parents=True, exist_ok=True)

    count = 0
    for bw, timings in BW_PROFILES.items():
        for pol_name, (l1d_pref, l2c_pref) in POLICIES.items():
            cfg = copy.deepcopy(base_cfg)
            exe_name = f"1C.{bw}.{pol_name}"
            cfg["executable_name"] = exe_name
            cfg["L1D"]["prefetcher"] = l1d_pref
            cfg["L2C"]["prefetcher"] = l2c_pref
            cfg["physical_memory"]["data_rate"] = bw
            cfg["physical_memory"]["tCAS"] = timings["tCAS"]
            cfg["physical_memory"]["tRCD"] = timings["tRCD"]
            cfg["physical_memory"]["tRP"] = timings["tRP"]
            cfg["physical_memory"]["tRAS"] = timings["tRAS"]

            out_path = cfg_dir / f"{exe_name}.json"
            with out_path.open("w", encoding="utf-8", newline="\n") as f:
                json.dump(cfg, f, indent=2)
                f.write("\n")
            count += 1

    print(f"Generated {len(WRAPPER_SPECS) * 2} wrapper modules and {count} JSON configs in {cfg_dir}")


if __name__ == "__main__":
    main()
