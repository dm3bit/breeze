# BT11P.3e.3 — Hot/cold application context

Experimental, GCC-first, Linux x86-64, strict C17, no LTO. No public API or production changes. Requires the preceding BT11P.3e.2 packages. The new forced-include model uses the existing guard-model include guard to select one consistent callback representation in every experimental translation unit. Never mix objects compiled with different layouts.

## Layouts

| Variant | Executor | Primary context | Secondary diagnostics |
|---|---|---:|---:|
| v6b | contiguous | 120 | 0 |
| v9a | split timeouts | 120 | 0 |
| v10r | contiguous | 128 | 0 (inline, accessed by pointer) |
| v10s | split timeouts | 128 | 0 (inline, accessed by pointer) |
| v10a | contiguous | 40 | 86 |
| v10b | split timeouts | 40 | 86 |

`v10r/v10s` are pointer-addressed inline controls. The pointer and input-field offsets match the split layout. The inline control includes two more bytes of total storage due to alignment, so it is not an exact byte-footprint match. `v10a/v10b` bind each context to its own separately allocated diagnostic element. All regions are allocated before warmup and kept alive through executor finalization. Contexts and their diagnostics must not be relocated or shallow-copied after binding. The checkers bind fresh backing storage on each initialization and reuse; the executor reset does not reset application counters. The `name`, input flags, time, samples and lifecycle error stay in primary context. All 38 counters and nine activation flags are preserved, including PATH/SEARCH progress and SEARCH resets. The inherited fixed-workload bound of 256 warmup + at most 65000 measured sweeps + 1 final exit applies; not an unrestricted 16-bit lifetime-counter design.

## Commands

```sh
python3 scripts/run_bt11p3e3.py --cc gcc --cpu 0 --quick --repeats 1 --no-counters
python3 scripts/run_bt11p3e3.py --cc gcc --cpu 0
python3 scripts/run_bt11p3e3.py --cc gcc --cpu 0 --sanitizers --verify-only
```

Default: 100000 agents, six layouts, two phase assignments, three traversals (linear, shuffled, blocks-256), three timing repetitions and three counter repetitions. Prefetch disabled. 108 timing and 108 counter processes. Six repetitions (`--repeats 6`) fully rotate the six within-group execution positions; default three is an intermediate screening run. Use `--no-counters` to omit counter processes. The report stores raw and paired timing CSVs and counter reports, plus primary/secondary storage bytes. All benchmark status/application/destruction digests must agree within a matched population, phase and sweep count. `summary.csv` compares baseline to pointer control, pointer control to split, baseline to split, and executor choices. Counter availability depends on OS permissions. No performance conclusions from local single-repetition smoke timings.

## Local verification

GCC 14.2 release O3, all six layouts, both trace configurations, two checkers per configuration. Fresh GCC ASan/UBSan trace-off library and targeted V10a/V10b differential and external-storage checks, six population cases per candidate, and one-agent maximum sweep tests. No new Clang or complete sanitizer matrix. The targeted sanitizer script and logs are included in the separate verification archive. The primary-region metric is allocated bytes, not a measured hot working set. Separate binaries may have different generated code and code placement. Synthetic independent agents and bounded counters remain limitations.
