# Fixed Trace Selection Rule & Train/Held-Out Split (P01)

Per the **ABL2 Rules for Honest Research**:
- *"Fix the trace list before looking at results. Never choose traces after seeing which ones favour your design."*
- *"Separate training traces from held-out traces. Tune on the first set only; report the second. State both numbers."*

## Deterministic Selection Procedure (`scripts/select_traces.py`)

1. **Source Manifests:**
   - Collection labels (`CAT`, `SUBCAT`) from `DPC4/scripts/dpc.1c.csv` (610 traces total: `SPEC17=92`, `AIML=80`, `Graph=79`, `Google=359`).
   - Exact file paths and byte sizes from `https://traces.rbera.com/dpc4/manifest.txt` (`data/manifest.txt`).
2. **Stratified Sampling (10 traces per suite = 40 traces total):**
   - Within each suite (`SPEC17`, `AIML`, `Graph`, `Google`), group traces by `SUBCAT`, sort `SUBCAT` alphabetically, and sort `TraceName` alphabetically inside each `SUBCAT`.
   - Select 10 traces per suite via deterministic round-robin across subcategories using a stride of `max(1, len(items) // 3)`.
3. **Balanced Train / Held-Out Split (5 train + 5 held-out per suite):**
   - Sort the 10 selected traces per suite by `(SUBCAT, TraceName)`.
   - Assign even indices (`0, 2, 4, 6, 8`) to **`train`** (20 traces, `27.99 GiB`) and odd indices (`1, 3, 5, 7, 9`) to **`heldout`** (20 traces, `33.92 GiB`).
   - Total download footprint: `61.90 GiB` across 40 traces.

## Suite Balance Verification

- **SPEC17:** `train = [3 SPECFP, 2 SPECINT]`, `heldout = [2 SPECFP, 3 SPECINT]`
- **AIML:** `train = [Bark, CLIP, Llama2-15M, Llama2-7B, SD-v1.4]`, `heldout = [BioGPT, Llama2-110M, Llama2-42M, RWKV, SD-v1.5]`
- **Graph:** `train = [2 GAP, 2 GMS, 1 Ligra]`, `heldout = [2 GAP, 1 GMS, 2 Ligra]`
- **Google:** `train = [Arizona, Charlie, Merced, Sierra.a.4, Tahoe]`, `heldout = [Bravo, Delta, Sierra.a.3, Sierra.a.6, Tango]`

Exact trace lists are frozen in:
- [traces/traces_train.csv](traces_train.csv)
- [traces/traces_heldout.csv](traces_heldout.csv)
- [traces/traces_all_pilot.csv](traces_all_pilot.csv)
