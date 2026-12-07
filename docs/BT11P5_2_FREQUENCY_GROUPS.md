# BT11P.5.2a — Grouped scheduler and differential correctness

This is benchmark-only code. The BT11P.5.1 scheduler remains unchanged and
is the differential oracle. No production runtime or population fixture is
modified. Timing and runtime integration belong to BT11P.5.2b and .5.2c.

## Representation and semantics

Construction sorts temporary `(period, phase, agent index)` records and
builds exact-sized contiguous arrays of occupied groups, buckets and 32-bit
agent indices. The scheduler owns these arrays and a cursor heap sized to
the number of occupied buckets. It does not retain the source slots. The
population is limited to UINT32_MAX and object sizes to PTRDIFF_MAX.
Initialize fresh storage or storage returned to zero by `bt52_destroy`;
never copy an owning scheduler. Destroy only initialized or zeroed storage.

For each group, collection selects the phases reached in the elapsed frame
interval. First collection selects phases through the initial frame; an
interval at least one period long selects every occupied phase. Otherwise,
one or two half-open phase ranges suffice, using binary search in the sparse
bucket array. No loop depends on the numeric size of the period or frame gap.

Direct collection emits indices in period/phase/index order. Ordered
collection merges the selected sorted index runs using a preallocated min
heap. Both modes coalesce missed deadlines and preserve the reference
capacity requirement (capacity >= population), strict monotonicity and
failure atomicity. Neither collection path allocates memory. Direct order
is not equivalent to ordered execution for callbacks with shared side effects.

Let G be occupied periods, B occupied buckets, D selected buckets, K due
agents. Selection costs O(sum(log(B_g + 1)) + D) across groups. Direct
enumeration adds O(K); ordered adds O(K log(D + 1)) with O(D) heap setup.
The sparse representation avoids allocation proportional to period values.
Persistent dynamic storage is N*sizeof(uint32_t) + G*sizeof(bt52_group_t)
+ B*(sizeof(bt52_bucket_t)+sizeof(bt52_cursor_t)), excluding allocator
metadata. Temporary construction records add N*sizeof(entry_t), plus any
implementation-specific qsort workspace. These are analytical estimates,
not measured memory results. Performance and alternative merge strategies
will be investigated in .5.2b.

## Verification

From the repository root, using the existing CMake benchmark/test targets:

```sh
cmake -S . -B build/bt11p5_2a -DCMAKE_BUILD_TYPE=Release \
  -DBREEZE_BUILD_TESTS=ON -DBREEZE_BUILD_BENCHMARKS=ON
cmake --build build/bt11p5_2a --parallel 4
ctest --test-dir build/bt11p5_2a --output-on-failure
```

For a focused sanitizer run (same compiler options as the previous
BT11P.5.1 verification runner on Linux):

```sh
mkdir -p build/bt11p5_2a-san
gcc -std=c17 -O1 -g -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie \
  benchmarks/bt11p5_1_schedule.c benchmarks/bt11p5_2_schedule.c \
  benchmarks/bt11p5_2_check.c -o build/bt11p5_2a-san/check
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  ./build/bt11p5_2a-san/check
```

The test compares exact ascending sequences for ordered collection, and
sorts a separate direct output before comparing to the reference. Equal
length and sequence also exclude duplicates and missing agents. Cases
include mixed, uniform, skewed and arbitrary periods, sparse very large
periods, exact 100,000-agent reference assignment, consecutive and skipped
frames, exhaustive small-period intervals, invalid calls, empty population,
and UINT64_MAX. Allocation-failure injection and runtime callback equivalence
are not included in this step.
