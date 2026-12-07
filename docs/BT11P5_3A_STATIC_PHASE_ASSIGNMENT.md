# BT11P.5.3a — Static phase assignment and workload distribution

Experimental only. The accepted BT11P.5.2c guard workload, generic runtime,
instance/context layout, scheduler implementations, and checksums are retained.
The new benchmark is derived from the existing population benchmark with phase
assignment and per-frame due-count instrumentation added. The old targets and
fingerprints remain unchanged.

## Policies

- `synchronized`: every phase is zero (deliberately bursty control).
- `randomized`: deterministic SplitMix-style mixing of seed + agent index,
  reduced modulo period; not a cryptographic or exactly unbiased sampler.
- `balanced_ordinal`: original per-group ordinal modulo period.
- `load_aware`: for the fixed harmonic periods 1, 2, 6, 30, count each group,
  then assign each group's remainder to distinct phases greedily minimizing the
  accumulated load over their occurrences in the 30-frame cycle. Full rounds
  contribute uniformly and are omitted from the optimization. Short periods
  precede long periods; ties select the lowest phase. Assign agents by cycling
  through the resulting phase permutation. No execution-cost weighting.

All policies preserve group membership and evaluation count over complete
30-frame cycles. Phase changes intentionally alter tick history, so application
and status checksums are compared between scheduler modes *within* a policy,
not across policies. Initial deadlines may differ between policies.

Assignment uses caller-owned slots and fixed-size automatic workspace, with no
heap allocation or additional retained metadata. The load-aware policy uses
480 bytes of phase permutation storage, 240 bytes of cycle-load storage,
8 size_t counters, and up to 30 bool flags (explicit array sizes only; not a
measured stack high-water mark). The ordinary scheduler storage is unchanged
for the same occupied-bucket structure; different policies can change the
number of occupied buckets. Phase assignment time excludes scheduler
construction, instance initialization, histogram and digest generation.

## Verification and measurements

The standalone check covers populations 0 through 257, all three frequency
distributions and four policies, independent exact per-frame index checks for
reference and ordered collection, deterministic assignments, full-cycle totals,
original ordinal equivalence, invalid inputs, and seed variation. Load-aware
peak-minus-minimum must be at most one for these harmonic-period cases.
The runner retains the previous scheduler differential checks and uses the
reference execution as an integration oracle for each policy. The runner also
checks independently computed cycle totals and synchronized counts, per-frame
counts, assignment digest determinism, and all applicable runtime digests.

The timed region is the same combined execution region as BT11P.5.2c. Cycle
statistics are calculated independently of the measured frame interval.
`cycle.csv` contains the full 30-frame histogram, `samples.csv` includes
per-frame latency and count, `raw.csv` and `summary.csv` contain latency,
assignment time, cycle min/max/mean/population standard deviation, peak-to-mean
ratio, and execution statistics. Peak evaluation count is not a guarantee of
peak CPU time. Cross-policy latency changes can reflect different behavior
histories and memory traversal as well as count smoothing.

Only consecutive frames are tested here; skipped-frame recovery and weighted
cost balancing belong to later milestones. Direct traversal is valid for this
agent-local fixture, not generally equivalent for shared-state callbacks.

## Reproduction

```sh
python3 scripts/run_bt11p5_3a.py --cc gcc --cpu 0 --quick
python3 scripts/run_bt11p5_3a.py --cc gcc --verify-only --sanitizers
powerprofilesctl set performance
python3 scripts/run_bt11p5_3a.py --cc gcc --cpu 0 --counts 1000 10000 100000 100002 --warmup 30 --frames 120 --repeats 3
```

Default distributions are mixed and low; add `--distributions mixed full low`
for the full-frequency control. Default seed is 42; `--seed` selects another
positive uint32 value. The quick mode executes 12 runs; sanitizer verification
executes 108 runs. The above acceptance matrix executes 288 runs. Use complete
30-frame multiples for fair cross-policy workload comparison. Non-divisible
population 100002 exercises overlapping ordinal remainders. Keep benchmark
results separate from production acceptance.
