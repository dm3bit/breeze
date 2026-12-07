// SPDX-License-Identifier: MIT
#ifndef BT11P5_1_SCHEDULE_H
#define BT11P5_1_SCHEDULE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t period;
    uint32_t phase;
} bt51_slot_t;

typedef struct {
    const bt51_slot_t* slots;
    size_t count;
    uint64_t last_frame;
    bool started;
} bt51_schedule_t;

/* Borrows immutable slots. Empty population is valid. */
bool bt51_init(bt51_schedule_t* s, const bt51_slot_t* slots, size_t count);
/* Strictly increasing absolute frames; coalesce missed deadlines into one visit.
 * Output capacity must cover the population. On failure state/output unchanged.
 * Output and schedule/slots must not overlap. Caller executes the list once.
 */
bool bt51_collect(bt51_schedule_t* s, uint64_t frame, size_t* due,
                  size_t capacity, size_t* written);
#endif
