# BT11P.3d.2 — Software prefetching

Experimental only. Extract into the existing BT11 repository. No production changes.
Uses V6b narrow contexts (120 bytes), 192-byte compact instances, same fixed
permutation and 256 warmup sweeps; the 65000 measured sweep bound remains.
Read-prefetch hints use GCC/Clang __builtin_prefetch(address,0,3). The targets
are context offset 0, instance offset 0, both, or selected offsets 0/64 in
context and 0/64/128 in instance. These offsets do not guarantee every cache
line is fetched, particularly for unaligned slots. No write hints or non-temporal
hints. Selection is outside the inner loop; prefetch prefix and ordinary tail
are distinct. Distance >= count disables all hints. No sweep wraparound.

## Screen

    python3 scripts/run_bt11p3d2.py --cpu 0 --cc gcc
    python3 scripts/run_bt11p3d2.py --cpu 0 --cc clang

Default 100000 agents, 4 repeats, 6 distances (1,2,4,8,16,32), 4 targets,
plus shuffled/sequential indexed and linear controls (108 timing processes).
Three counter repetitions for controls and distances 4,8,16 (45 processes).
Counter absence is recorded, not treated as successful counter collection.

## Validate

Select candidate target(s) and distance(s) based on screen results; example:

    python3 scripts/run_bt11p3d2.py --cpu 0 --cc gcc --stage validate --targets both lines --distances 4 8

Validation compares each candidate to the corresponding no-prefetch control
on globally shuffled, sequential, blocks-32 and blocks-256 traversal, plus
linear reference. The example has 21 configurations, 84 timing processes and
63 counter processes. Run separately per compiler. `--quick --repeats 1` is
a diagnostic (1000 agents, distance 4); `--no-counters` disables profiling.
`--analyze PATH` regenerates reports. See ratios.csv for paired candidate /
matched no-prefetch ratios; locality recovery is reported only for shuffled
candidates relative to matched indexed sequential and shuffled controls.

All reported local timing samples are single-repetition diagnostics. Existing
order checks and differential checks are retained. Separate sanitized loop
checks were run at 1,4,5,257 agents using earlier sanitizer libraries; this
is not a complete fresh sanitizer matrix. No local hardware counters.
