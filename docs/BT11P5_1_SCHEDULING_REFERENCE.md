# BT11P.5.1 — Population scheduling reference

Experimental, single-owner, serial scheduling; no production changes. C17 scheduler
has no Breeze or OS dependency. Linux runner and benchmark use POSIX clocks.

A slot has a positive integer period in simulation frames and phase in
[0, period). Frames start at zero, but the first collection may use a later
frame. The first collection selects every slot whose first deadline is at or
before that frame. Later collections select slots with at least one deadline
in (last_frame, frame]. Missed deadlines coalesce; no replay. Frames must
strictly increase; UINT64_MAX is supported as the final frame, not wraparound.
The slot table is borrowed and immutable. Output capacity must cover the entire
population, and output, slots and scheduler state must not overlap. On invalid
arguments or non-increasing frame, collection leaves state/output unchanged.
Caller executes each returned index once, in ascending order; no retry protocol,
concurrent mutation, or dynamic period changes yet. Empty population is valid.

The O(N) scan is the reference, not intended as the optimized scheduler. Per
agent storage is 8 bytes for slots plus sizeof(size_t) in the due list. No
allocation inside selection. The reference collects due IDs, not runs of IDs;
subsequent optimizations must preserve selection semantics.

The generic guard benchmark uses contiguous caller-owned instances, 16-bit
bounded diagnostics, and an interleaved 5/15/30/50 percent group assignment
(periods 1/2/6/30). Group ordinal modulo period staggers initial phases. At a
nominal 60 Hz these correspond to 60/30/10/2 Hz; the actual synthetic guard
clock advances 0.25 simulated seconds per frame to exercise transitions. The
clock is absolute rather than advanced on every evaluation. Visible, critical,
blocked and animation_done are sampled on due evaluations; the synthetic
remembered event is latched if its deadline was crossed since the previous
sample. Skipped evaluations do not execute actions or resample conditions.
This changes behavior relative to full-rate ticking. The full-rate benchmark
is a different workload, not a semantic equivalence oracle.

The independent LOD oracle uses modulo selection on consecutive frames; the
standalone scheduler test enumerates all deadlines across gaps. Integration
checks compare evaluation counts, min/max due, ordered status hash, application
hash and post-destruction hash; this is not per-agent state differential proof.
The benchmark measures complete serial frame loop including schedule scan,
input sampling, tick and per-evaluation status hashing. Initialization and
finalization excluded; no warm-up (initial behavior included). This is not a
matched BT11P.4.6 timing comparison and is not a frame-latency distribution.

Run from repository root:

    python3 scripts/run_bt11p5_1.py --cc gcc --cpu 0 --quick --repeats 1
    python3 scripts/run_bt11p5_1.py --cc gcc --cpu 0
    python3 scripts/run_bt11p5_1.py --cc gcc --cpu 0 --sanitizers --verify-only

Default 10k and 100k agents, 120 frames, 3 repetitions, 12 timing processes
plus two oracle processes and 30 integration verification processes. Results
include raw.csv and all logs. No new threading, no specialized executor, no
allocation interception or TSan in this single-owner reference. Future steps
include efficient groups, burst comparison, dynamic frequency changes,
responsiveness tests and parallel integration.
