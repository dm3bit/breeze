// SPDX-License-Identifier: MIT
#ifndef BT11P5_3_RECOVERY_H
#define BT11P5_3_RECOVERY_H
#include "bt11p5_1_schedule.h"

typedef struct {
    uint64_t oldest;
    bool pending;
    bool selected;
} bt53_recovery_state_t;

typedef struct {
    size_t index;
    uint64_t oldest;
    uint32_t slack;
} bt53_recovery_candidate_t;

typedef struct {
    const bt51_slot_t* slots;
    const uint32_t* lateness;
    bt53_recovery_state_t* state;
    bt53_recovery_candidate_t* scratch;
    size_t count;
    uint64_t last_frame;
    bool started;
} bt53_recovery_t;

typedef struct {
    size_t arrivals; /* agents with >=1 new nominal deadline */
    size_t coalesced; /* arrivals to already pending agents */
    size_t mandatory;
    size_t executed;
    size_t deferred;
    size_t budget_excess;
    size_t violations; /* executed later than oldest deadline + tolerance */
    uint64_t max_age; /* oldest nominal deadline to execution, in frames */
} bt53_recovery_stats_t;

/* Borrow immutable slots/lateness and exclusive caller-owned state/scratch,
 * each with capacity >= count. All arrays, scheduler, outputs must not overlap.
 * Invalid calls leave state/output unchanged. No allocations. */
bool bt53_recovery_init(bt53_recovery_t* s, const bt51_slot_t* slots,
    const uint32_t* lateness, size_t count, bt53_recovery_state_t* state,
    bt53_recovery_candidate_t* scratch, size_t workspace_capacity);

/* Strictly increasing absolute frames. Soft budget: mandatory work always runs.
 * Optional work ordered by remaining slack, oldest deadline, index; output
 * always ascending index. UINT64_MAX drains all pending work. Capacity >= count.
 * Collection commits execution; caller must execute returned indices once. */
bool bt53_recovery_collect(bt53_recovery_t* s, uint64_t frame, size_t budget,
    size_t* due, size_t capacity, bt53_recovery_stats_t* stats);
#endif
