# BT8 release acceptance

The BT8 series adds standard behaviors (`breeze_std.h`), shallow owned node
parameters, evaluation/time timeout and cooldown decorators, and unbounded
repeat/retry policies. The deterministic advanced guard example combines them.
Core ticking still allocates no library memory. The application owns simulation
clock and randomness and supplies callbacks; no system time or global RNG.

Contracts: consult STANDARD_BEHAVIORS.md, OWNED_PARAMETERS.md, TIMEOUTS.md,
COOLDOWNS.md, UNBOUNDED_REPETITION.md and ADVANCED_GUARD.md. In particular, copied
parameters do not recursively own pointer targets, cooldown history survives
internal interruption but not explicit abort or runtime-error reset, and time
limits are cooperative checks rather than hard callback deadlines. Unbounded
repetition performs one child evaluation per visit. Existing release documents
should be updated to reflect these contracts before publication.

## Local release gates

- [ ] Both compiler BT8.6 paired experiments completed; raw CSVs retained.
- [ ] Release and ASan/UBSan CTest gates pass (19 candidate targets on Linux,
  non-LTO); investigate any incomplete result or layout mismatch.
- [ ] Review ordinary tick, population, allocation and cancellation regressions;
  noisy results are not proof of equivalent performance.
- [ ] Verify all candidate-only behavior benchmarks and advanced population.
- [ ] Strict library-only build with `-Werror` under both compilers.
- [ ] LTO Release builds and CTest under both compilers (18 targets; OOM linker
  wrapping excluded); document toolchain limitations if unsupported.
- [ ] External consumer including both public headers; verify C and C++ where
  supported; record platform coverage (Linux is not Windows or ARM64 coverage).
- [ ] Review API/README and version macros/CMake project version before tagging.
- [ ] Record known limitations and final production performance baselines.

Example strict library build:

```sh
cmake -S . -B build/bt86-strict-gcc -DCMAKE_C_COMPILER=gcc \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-Werror \
    -DBREEZE_BUILD_TESTS=OFF -DBREEZE_BUILD_EXAMPLES=OFF \
    -DBREEZE_BUILD_BENCHMARKS=OFF
cmake --build build/bt86-strict-gcc --parallel
```

Example LTO verification (repeat with clang on a supported LTO toolchain):

```sh
cmake -S . -B build/bt86-lto-gcc -DCMAKE_C_COMPILER=gcc \
    -DCMAKE_BUILD_TYPE=Release -DBREEZE_ENABLE_LTO=ON \
    -DBREEZE_BUILD_TESTS=ON -DBREEZE_BUILD_EXAMPLES=ON
cmake --build build/bt86-lto-gcc --parallel
ctest --test-dir build/bt86-lto-gcc --output-on-failure
```

No version change or release tag is part of this benchmark increment.
