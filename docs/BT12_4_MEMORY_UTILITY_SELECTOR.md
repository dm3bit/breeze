# BT12.4 — Memory Utility Selector

Status: implemented; local correctness and ordinary-tree regression checks passed. Controlled hardware performance acceptance pending. BT12.5 reactive utility and hysteresis are not implemented.

## API and contract

`breeze_builder_utility_selector(builder, &desc)` accepts `BREEZE_COMPOSITE_MEMORY` and a zero switch threshold. Each completed direct child must be configured with `breeze_builder_set_child_utility` or `_copy`, by zero-based ordinal. Missing callbacks cause a sticky structure error at selector close. Borrowed parameters must remain valid; copied parameters are independent immutable allocations in the builder and each finalized tree, and append-tree copies owned parameters again. Nested pointers remain borrowed. The selector configuration is copied. Utility callbacks should be observational and safe for concurrent invocation on independent instances, including access to any shared parameters.

Each fresh activation calls utility callbacks in declaration order. Finite positive scores are eligible; zero and negative scores exclude a candidate. The first NaN or infinity returns `BREEZE_ERROR_INVALID_UTILITY` before any candidate is ticked; subsequent score callbacks are not invoked. Normal top-level tick error recovery resets the instance and aborts active actions, and leaves the caller's status output unchanged. Callback effects are not transactional.

The captured ranking remains fixed while a child runs, including across skipped evaluations or sleep. On failure the next highest captured score is tried, with lower preorder index breaking ties. Success, exhaustion or cancellation clears progress; the next activation captures new scores. No candidate is attempted twice per activation. A selector with no eligible candidates returns FAILURE. No RNG is used.

## Representation

Optional shared preorder-indexed utility table (`callback`, `parameters`, `owned_size`) uses 24 bytes per tree node on the measured 64-bit build, plus copied payload allocations when requested. Ordinary trees have no table; private tree header grows by one pointer. Utility metadata is independent of incoming weights and existing action/condition parameter ownership. The shared node descriptor remains 72 bytes.

Per-instance utility state uses an 8-byte header (running child and remaining count), plus a flexible array of 16-byte `(double score, uint32_t child)` entries including alignment padding, on the tested build. Only utility nodes allocate this state. A max heap prepares the snapshot in O(k) time and extracts the highest-ranked remaining candidate in O(log k), using the lower child index as tie breaker. Worst-case exhaustion O(k log k); resuming a running child O(1) selector overhead. This is a deliberate refinement of the eager ranking sort from BT12.1; behavior is equivalent. No execution-time heap allocations, no mutable shared state. Scores are retained with candidates rather than using separate scratch and ranking arrays.

Inspection exposes the utility kind, memory policy and running preorder child index via existing composite state. Text and Graphviz label `MemoryUtilitySelector`; neither invokes utility callbacks nor reports historical scores. Existing trace events apply unchanged. BT12.5 will extend the policy, score reevaluation and explicit preemption semantics.

## Verification

Baseline: accepted BT12.3; all 34 source/benchmark fingerprints match the user archive `bt12_3-regression.zip` candidate. GCC Release and Clang Debug with tracing, ASan and UBSan: 43/43 CTest targets each. Eight utility tests: snapshot/fallback/ties, invalid and ineligible scores, cancellation and inspection, copied parameter composition after source destruction, validation, 301-child ranked exhaustion, allocator failures/no tick allocations, sleep/resume and independent instances (including Graphviz and indexed batch execution). No utility-specific parallel throughput or ThreadSanitizer measurements.

Focused existing GuardAI regression runner (100,000 instances, 60 measured frames, 30 warmup, 3 repeats, GCC Release, CPU 0): 12/12 exact semantic digests. Layout probe: guard 216 B, condition 32 B, wait 56 B, aligned parallel 304 B, unchanged. Median per-run mean latency in microseconds: full 5450.65 baseline / 5379.79 candidate; mixed 2203.33 / 2169.95. Local maximum frames noisy (over 20 ms in both implementations across workloads), so no reliable tail improvement or general performance gain claimed. GuardAI does not contain utility nodes. Controlled hardware check remains pending.

## Reproduce

Create a worktree at the committed accepted BT12.3 revision before applying the patch. Run the complete production tests and the existing `scripts/run_bt11i2.py --baseline ../breeze-bt12_3-base --cc gcc --cpu 0 --frames 60 --out benchmark-results/bt12_4-regression`. The shared benchmark sources must be present in both worktrees. No new performance framework is needed.
