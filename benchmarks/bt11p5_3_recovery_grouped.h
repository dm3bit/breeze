// SPDX-License-Identifier: MIT
#ifndef BT11P5_3_RECOVERY_GROUPED_H
#define BT11P5_3_RECOVERY_GROUPED_H
#include "bt11p5_3_recovery.h"
#include "bt11p5_2_schedule.h"

/* Owns grouped arrivals and pending workspace; borrows immutable slots/late.
 * Fresh/destroyed destination only; no copying. Collection is allocation-free.
 * Same collection contract as the reference, count <= UINT32_MAX. */
typedef struct {
    bt52_schedule_t arrivals;
    const bt51_slot_t* slots;
    const uint32_t* lateness;
    uint64_t* oldest;
    unsigned char* pending;
    uint32_t* heap;
    size_t heap_count;
} bt53_recovery_grouped_t;

bool bt53_recovery_grouped_init(bt53_recovery_grouped_t* s, const bt51_slot_t* slots,
    const uint32_t* lateness, size_t count);
void bt53_recovery_grouped_destroy(bt53_recovery_grouped_t* s);
bool bt53_recovery_grouped_collect(bt53_recovery_grouped_t* s, uint64_t frame,
    size_t budget, size_t* due, size_t capacity, bt53_recovery_stats_t* stats);
#endif
