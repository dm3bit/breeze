# BT11P.5.3c.2b.1 — Recovery scheduler refinement

The production library and the accepted strict, reference-recovery and grouped-
recovery implementations are unchanged. This experiment adds a separate refined
collector with a fixed construction-time policy. The reference contract (oldest
pending deadline, mathematical deadline priority, index tie-break, mandatory work
before optional admission, soft budget, ascending output and terminal drain)
remains unchanged.

## Variants

* `strict_grouped`: existing strict ordered scheduling control.
* `recovery_reference`: existing recovery oracle.
* `recovery_grouped`: unchanged per-agent heap recovery control.
* `recovery_bypass`: mandatory new arrivals bypass the heap. The sorted arrival
  array is compacted in place, and the mandatory count is known before optional
  admission. Previously pending arrivals coalesce as before. If nothing is popped
  from the heap, the compacted output is already sorted; otherwise use the
  existing index heapsort, except for the all-agents-due shortcut.
* `recovery_bitmap`: bypass plus selection bitmap for mixed admitted output.
  Mark indices, enumerate nonzero words and clear them. Low-bit enumeration uses
  portable C17 integer operations, no platform intrinsics. Storage is
  `ceil(count/64)*sizeof(uint64_t)`; the 100k case adds 12,504 bytes. Traversal is
  O(N/64+E) rather than O(E log(E+1)). Sorted-only and all-agents-due shortcuts
  remain available.
* `recovery_bulk`: bitmap variant plus append optional arrivals, then bottom-up
  heapify if new optional arrivals were appended. Rebuild cost O(P+A) versus
  O(A log(P+A)) worst-case insertion. This is intentionally not adaptive:
  rebuilding a large existing heap for a small arrival batch can be a regression.

The refined object embeds the original grouped state and allocates only the
optional bitmap in addition to it. All allocation is at construction. The
original collector is preserved byte-for-byte; private deadline/heap helpers
are mirrored in the experimental implementation to avoid changing its control.
The same backlog-free predicate bypasses all heap and bitmap work. The slow path
also uses the consecutive-frame age shortcut when processing new arrivals.
The fast/slow benchmark category continues to mean eligibility for the original
backlog-free predicate, not whether individual optimizations eliminated heap work.

## Verification and performance

The accepted c.2a independent-oracle fixtures run again for each refinement:
158,400 collections per variant, plus the exact 100k scenario (360 collections
per variant), boundary cases, rejected-call preservation, pending membership and
oldest deadlines, ordered output and all statistics. The large report checks that
bitmap words are clear after each collection. The existing verification runner
is invoked unchanged before the new verification and benchmark.

The runner derives from c.2b, with the same populations, distributions, budgets,
scenarios, timing boundaries, samples, warmup digest checks and category metrics.
It compares all recovery variants with the reference on every collection and
keeps the strict scheduler as a performance control. `speedup_vs_grouped` reports
matched-run mean speedup. All timings are scheduler-only. Memory is requested
storage, not RSS; allocator metadata, compiler stack and libc sort workspace are
excluded, as in c.2b. The shared executable and duplicated collector helpers can
change compiler code layout; compare the variants within matched repetitions.

```sh
python3 scripts/run_bt11p5_3c2b1.py --cc gcc --cpu 0 --quick
python3 scripts/run_bt11p5_3c2b1.py --cc gcc --verify-only --sanitizers
powerprofilesctl set performance
python3 scripts/run_bt11p5_3c2b1.py --cc gcc --cpu 0 --counts 1000 10000 100000 --warmup 30 --frames 120 --repeats 3
```

Expected run counts: 108 quick, 216 verification-only, 972 full. For a focused
intermediate run use `--counts 100000 --distributions mixed full --repeats 1`.
For isolated single gaps the maximum or individual gap sample is more informative
than a percentile. Do not interpret the strict scheduler's output as semantically
equivalent under deferral. Neither latency violations nor budget excess may be
hidden by a refinement; these must remain identical to the reference.

## Preliminary local evidence

GCC quick and sanitizer matrices passed. GCC and Clang strict builds and the
new CTest target passed. The larger local timing run timed out after completing
all three repetitions of the 100k mixed cases and some full-frequency cases;
18,600 available recovery-to-reference collection records were independently
compared and matched. No complete 972-run performance acceptance is claimed.
The environment was not pinned or performance-profile controlled. Mixed mean
latencies (microseconds; medians of three per-run means):

| Scenario | Reference | Grouped | Bypass | Bitmap | Bulk |
|---|---:|---:|---:|---:|---:|
| steady | 423.93 | 49.77 | 49.00 | 47.99 | 49.40 |
| short_gap | 622.32 | 322.46 | 233.10 | 171.55 | 167.90 |
| long_gap | 484.04 | 369.84 | 167.07 | 120.35 | 122.79 |
| repeated_gaps | 1094.66 | 2323.03 | 1270.42 | 787.68 | 795.41 |
| overload | 597.90 | 4657.33 | 3754.41 | 2527.20 | 2918.02 |
| unrestricted | 437.14 | 86.66 | 95.40 | 85.69 | 98.41 |

Mandatory bypass substantially reduces gap-frame latency, but sustained mixed
frequency overload remains expensive. Bulk heapify is not uniformly better.
There is no production selection at this stage. If the controlled acceptance
run confirms persistent overload regressions, consider grouped priority queues
or a dense recovery fallback in a separate experiment. Allocation-failure
injection and the full production unit suite were not run in this milestone.
