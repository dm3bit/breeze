# BT8.6d — local verification

GCC 14.2 and Clang 17: V0 (12 targets), V1–V4 (19 each) passed Release and
ASan/UBSan, 352 CTest target executions in total. The final V3/V4 builds were
completed manually with equivalent CMake flags after the serial build-only
runner was interrupted by the tool timeout. All three candidate runtime files
compiled under strict C17 warnings with -Werror on both compilers.

Single-repetition GCC smoke experiment using the prebuilt five variants:
24 runtime, ten legacy population workloads (100 agents), 15 standard
microbenchmarks, two advanced population workloads (100 agents). All 82
processes completed; all 289 comparison rows classified SMOKE, none incomplete
or layout mismatch. This is not a controlled acceptance result. No Clang
performance experiment, LTO or additional platform verification was performed.

Median of per-workload paired percentage changes (not an aggregate throughput
measurement):

| Comparison | Runtime | Legacy agents | Standard | Advanced agents |
|---|---:|---:|---:|---:|
| V0→V1 | +25.36% | +31.41% | — | — |
| V0→V2 | +1.97% | +2.43% | — | — |
| V0→V3 | +0.99% | +3.01% | — | — |
| V0→V4 | +3.53% | +12.45% | — | — |
| V1→V2 | -19.13% | -22.74% | -10.88% | -13.87% |
| V1→V3 | -20.14% | -22.05% | -12.17% | -15.14% |
| V1→V4 | -11.25% | -10.05% | +0.33% | -13.05% |

V2/V3 are promising; V4 remains a control. Full performance acceptance remains
pending independent repeated measurements on the target machine.
