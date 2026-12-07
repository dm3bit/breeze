# Performance and reproducibility

The current maintained benchmark catalog is [benchmarks/README.md](../benchmarks/README.md).
Historical BT7–BT11P research is retained in the pre-cleanup checkpoint/archive,
not the active build. Those experiments require their original source layouts,
compiler options and recorded fingerprints; do not edit their expected hashes
to force them to run against current production code.

## Recommended regression workflow

1. Keep a frozen accepted baseline checkout separate from the candidate.
2. Run production CTest, including examples, before measuring performance.
3. Use `scripts/run_bt11i2.py` for focused ordinary-tree comparison. It builds
   both variants with the same compiler and flags, checks frozen benchmark
   inputs and exact semantic digests, and reports layouts and raw frame times.
4. Use `scripts/run_bt11i7.py` or `scripts/run_bt12_6.py` when a change concerns
   population execution, scheduling or advanced selectors. Their verification
   modes are deliberately small; full runs measure latency separately.
5. Keep raw CSVs, metadata, logs and source hashes with the accepted revision.
   Record power settings, affinity, compiler and build flags. Avoid timing
   concurrent workloads. Short runs and noisy tails are not strong statistical
   evidence; do not discard inconvenient measurements silently.

## Accepted BT12 evidence (development machine)

The final BT12 comparison against BT11I.7 (100,000 GuardAI agents, GCC 13.3.0,
Release, one CPU, 30 warmup and 60 measured frames, three repetitions) retained
identical semantic digests and instance strides of 32/56/216/304 bytes for
condition, wait, GuardAI and aligned Parallel fixtures. Median per-run mean
latency in microseconds was 4803.30 vs 4822.18 (full), and 1774.70 vs 1768.33
(mixed). These measurements indicate no material cumulative ordinary-tree
regression on that machine, not a guarantee of equal performance everywhere.

The combined advanced NPC workload on the same machine used 100,000 resident
agents, four participants, 30 warmup and 120 measured frames, three repetitions.
Median elapsed means in microseconds:

| Workload | Serial | Parallel |
|---|---:|---:|
| Full | 6985.48 | 2592.68 |
| Mixed periodic | 3156.38 | 918.34 |
| 50% sleeping | 1038.43 | 318.24 |
| 90% sleeping | 196.66 | 76.71 |

At 60 FPS, 2% of a frame is about 333 us. The 50%-sleeping case meets this
mean target only in parallel and has deadline misses; the 90%-sleeping case
met it throughout the measured frames. All-active and mixed-period workloads
do not meet that budget. The measured application uses synthetic callbacks,
not real perception, navigation, animation or rendering. Process CPU time and
wall time are distinct; parallel execution can consume more total CPU.

The advanced NPC tree uses a 304-byte instance stride and a 308-byte context
including diagnostics. The ordinary GuardAI instance remains 216 bytes. These
are workload- and ABI-specific measurements, not public layout contracts.
Allocator-requested storage excludes allocator overhead and thread stacks;
RSS is allocator/OS dependent. No cross-platform latency, memory or race-freedom
guarantee is implied.

The complete acceptance archive should be retained alongside its original
revision. The milestone-specific notes in this directory record earlier local
experiments, whose pending acceptance wording reflects their original dates.
