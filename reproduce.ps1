param(
    [ValidateSet("train", "heldout", "all")]
    [string]$Split = "heldout",
    [string]$TraceDir = "C:\champsim_traces\dpc4",
    [switch]$FastDev,
    [switch]$SkipDownload,
    [switch]$AnalyzeOnly
)

$ErrorActionPreference = "Stop"
$RepoRoot = $PSScriptRoot

Write-Host "=== [1/4] Storage Budget Verification ==="
python "$RepoRoot\scripts\storage_budget.py"

if (-not $AnalyzeOnly) {
    if (-not $SkipDownload) {
        Write-Host "=== [2/4] Check/Download Fixed Trace Split ($Split) ==="
        python "$RepoRoot\scripts\download_traces.py" --split $Split --trace-dir $TraceDir
    }

    Write-Host "=== [3/4] Build & Run Inside Docker (Ubuntu 24.04 + GCC) ==="
    docker build -t aca-p01-champsim "$RepoRoot"
    $fastFlag = if ($FastDev) { "--fast-dev" } else { "" }
    docker run --rm `
        -v "${RepoRoot}:/workspace" `
        -v "${TraceDir}:/traces" `
        -e TRACE_DIR=/traces `
        aca-p01-champsim `
        bash -c "bash scripts/build_all.sh && python3 scripts/run_experiments.py --split $Split --trace-dir /traces $fastFlag"
}

Write-Host "=== [4/4] Analyze Results & Regenerate Figures (Inside Docker) ==="
$plotSplit = if ($Split -eq "all") { "heldout" } else { $Split }
docker run --rm `
    -v "${RepoRoot}:/workspace" `
    aca-p01-champsim `
    bash -c "python3 scripts/analyze_results.py && python3 scripts/plot_figures.py --split $plotSplit"
