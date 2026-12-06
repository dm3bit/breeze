# Historical microbenchmark baselines

Original CSVs from BT4.2, BT4.3 and BT4.4, measured on the user's machine.
All use 4096 operations per sample. Compare exact benchmark names only.
Parallel has no historical CSV in this package. The older runs lack complete
machine/build metadata, so differences are signals for investigation, not proof.

Run `bash scripts/run_benchmarks.sh` from the project root. Three independent
runs per suite by default. Set BREEZE_BENCH_REPEATS=1 for smoke testing only.
Optional first argument chooses a fresh results directory. The script preserves
raw CSV, console logs, exit codes, compile commands and machine/build metadata.
A failed executable run is excluded wholesale. A CI above 2.5% is rejected;
spread above 5% (range divided by median) is flagged. A historical change above
10% in either direction is a heuristic investigation flag, not a statistical test.
The script returns nonzero for missing, failed or noisy samples. Performance
flags alone do not fail it. No CPU settings are modified.
