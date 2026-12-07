// SPDX-License-Identifier: MIT
#ifndef BT11P5_2_SCHEDULE_H
#define BT11P5_2_SCHEDULE_H
#include "bt11p5_1_schedule.h"

typedef struct {
    uint32_t phase, offset, count;
} bt52_bucket_t;

typedef struct {
    uint32_t period, first_bucket, bucket_count;
} bt52_group_t;

typedef struct {
    uint32_t next, end;
} bt52_cursor_t;

typedef struct {
    bt52_group_t* groups;
    bt52_bucket_t* buckets;
    uint32_t* indices;
    bt52_cursor_t* heap;
    size_t count, group_count, bucket_count;
    uint64_t last_frame;
    bool started;
} bt52_schedule_t;

typedef enum {
    BT52_ORDERED,
    BT52_DIRECT,
    BT52_ORDERED_FAST,    /* Single-run and complete-population shortcuts. */
    BT52_ORDERED_SMALL    /* Shortcuts plus small-width merge. */
} bt52_order_t;

/* Initialize a fresh or destroyed object. Copies slots; count <= UINT32_MAX.
 * Failure leaves the destination unchanged. Owning object: do not copy.
 */
bool bt52_init(bt52_schedule_t* s, const bt51_slot_t* slots, size_t count);
void bt52_destroy(bt52_schedule_t* s);
/* Same capacity, monotonicity and non-overlap contract as bt51_collect.
 * Direct order is period, phase, then index, not global index order.
 * No allocation; a schedule is not concurrently callable.
 */
bool bt52_collect(bt52_schedule_t* s, uint64_t frame, size_t* due,
                  size_t capacity, size_t* written, bt52_order_t order);
#endif
