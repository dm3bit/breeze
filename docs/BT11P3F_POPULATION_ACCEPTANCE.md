# BT11P.3f — Population-layout acceptance

GCC-only experimental comparison, no production source changes. Requires the previously installed BT11P.3e.3 package and its dependencies. The fingerprint manifest validates 86 files.

## Matrix

V6b (192-byte primary instance, 120-byte context) versus V9a (152-byte primary instance, 48-byte secondary timeout region, 120-byte context). Both use the narrow bounded guard context and the same scripted workload. Each layout runs linear, blocks-256, shuffled, and shuffled@lines-32, under correlated and decorrelated initial phase assignments. Default count 100000, 3 timing repetitions, 3 counter repetitions: 48 timing and 48 counter processes. Order generation, initialization, warmup and checksums are outside the timed region. Orders are fixed across sweeps; groups randomized per repetition and layout order alternates. Prefetch/no-prefetch comparisons are matched by repetition, not necessarily adjacent in execution order.

`shuffled@lines-32` issues the same five read hints at distance 32 for each layout: context offsets 0 and 64, primary instance offsets 0, 64 and 128. All addresses remain inside the current allocated object; the secondary timeout region is intentionally not prefetched. These are selected addresses, not guaranteed full cache-line coverage. No prefetch for linear or blocks-256. A bounded prefix and ordinary tail prevent lookahead outside the permutation. The same visitation operation is used in each loop.

## Commands

```sh
python3 scripts/run_bt11p3f.py --cc gcc --cpu 0 --quick --repeats 1 --no-counters
python3 scripts/run_bt11p3f.py --cc gcc --cpu 0
python3 scripts/run_bt11p3f.py --cc gcc --cpu 0 --sanitizers --verify-only
```

The verification-only sanitizer command builds release and sanitizer configurations with trace off/on, runs differential and external-slot checkers, and checks the actual sanitized population loops at counts 1, 32, 33 and 257 in trace-off builds. Both semantic and transcript checks must match. The bounded counter workload limits measured sweeps to 65000 with 256 warmup sweeps; this is not an unrestricted lifetime counter representation.

Reports: raw.csv, summary.csv (layout comparisons per traversal and prefetch comparisons per layout), counters.csv, counter_summary.csv, metadata.json and logs. Counter availability depends on host perf permissions. Counter measurements are separate processes from timing. Primary_bytes excludes indices; total_bytes includes index and cold storage. The default 3 repeats only partially balances positions. Use --repeats 4 for a fully balanced two-layout timing schedule if needed.

## Acceptance

Require matching status/application/destruction checksums, existing normalized differential transcript, expected sizes and successful lifecycle and prefetch boundary checks. Prefer linear and blocks-256 throughput, then cycles and cache counters. Keep V6b if V9a's improvements do not justify the additional pointer and storage region. Choose shuffled prefetch policy independently for each layout; prefer no prefetch on linear and large blocks. Treat noisy paired ratios cautiously. No production API or multithreading changes are included. Cross-compiler and complete final sanitizer/production acceptance remain later work.

## Local verification scope

GCC 14.2 release runner completed both trace configurations, eight checker executions, 16 quick measurements and report generation. The complete sanitizer invocation timed out while compiling a checker after fresh sanitizer library construction. Targeted GCC -O0 ASan/UBSan population loops linked against that library passed 64 cases across the two layouts, four counts, two phase assignments and four traversal policies, plus two max-duration cases. Both over-limit sweep counts and invalid linear prefetch requests were rejected. All semantic checksums matched within corresponding workloads. An additional single-repetition 100000-agent smoke experiment completed all 16 cases with matching checksums. No local hardware counters collected. Smoke timings are noisy and do not establish acceptance.
