# Performance and reproducibility

## Release baseline (BT7.5b)

Record results from the selected V3 production revision with the existing runners. Run `bash scripts/run_release_baseline.sh gcc 0` and repeat for clang. This runs 24 runtime microbenchmarks, all 45 multi-agent cases (including Parallel), 72 allocation cases and 60 cancellation cases, three independent repetitions each. Linux, Python 3, CMake, compiler, taskset, and initialized vendor dependencies are required. Keep the machine idle and power configuration consistent; record compiler version, source revision and build flags. The runtime suite uses its existing historical analyzer; the other runners report their own stability classifications. Do not interpret an accepted process as a stable timing estimate. Archive the raw CSVs, metadata and logs; build folders may be excluded. Final V3 baseline measurements are pending.

## Prior evidence (not a final release baseline)

The BT7.4d.3 four-variant comparison on the development machine measured the following median times for a running stateless-heavy subtree with 4,096 leaves: GCC V0 3,246.69 ns, V3 7.09 ns; Clang V0 3,065.16 ns, V3 10.27 ns. These correspond to approximate ratios of medians of 458x and 298x. Most comparisons were noisy (553 of 600); these are descriptive estimates, not statistically stable speedup claims. The independent-agent population workloads are synthetic and exclude expensive game-specific callbacks.

The earlier BT7.4c wide sequence (1,026 nodes) needed five bytes of execution state; indexed initialization and destruction were roughly two orders of magnitude faster than full-node traversal in noisy measurements. The index adds no instance storage. Mixed trees allocate a shared index of stateful nodes; fully stateful and stateless definitions use implicit representations.

Known trade-off: BT7.4d.3 GCC Parallel running (64) had a +20.21% paired time estimate, running (8) +12.78%, and activate/abort (64) +15.85%; all were noisy. Mixed guard population throughput remained within about 5% of V0 in that experiment. The dedicated Parallel population benchmark must be included in release baseline measurements. Do not claim the trade-off has disappeared without evidence.

Report times per operation, population size, traversal order, compiler and stability status. Allocation RSS is allocator/OS-dependent and not a live-allocation counter. No cross-platform performance guarantee is implied.
