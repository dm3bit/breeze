// SPDX-License-Identifier: MIT
#ifndef BT11P5_4_DYNAMIC_H
#define BT11P5_4_DYNAMIC_H
#include "bt11p5_1_schedule.h"

/* Focused AI-LOD probe: periods 1, 2, 6, 30. Fixed population, explicit phase.
 * Calls are serialized. Changes occur between collections, effective strictly after last collected frame.
 * Before first collection, changes replace initial configuration. No immediate wake.
 * Owns storage; initialize fresh/destroyed objects, do not copy. */
typedef struct {
    uint64_t* bits;
    uint8_t* membership;
    size_t count, words;
    size_t populations[39];
    uint64_t last_frame;
    bool started;
} bt54_dynamic_t;

bool bt54_init(bt54_dynamic_t* s, const bt51_slot_t* slots, size_t count);
void bt54_destroy(bt54_dynamic_t* s);
bool bt54_set(bt54_dynamic_t* s, size_t agent, bt51_slot_t slot);
/* Choose least-populated phase, ties lowest; unchanged period is a no-op. */
bool bt54_set_period(bt54_dynamic_t* s, size_t agent, uint32_t period);
/* Same ordered, coalesced, monotonic, non-overlap and capacity contract as bt51_collect. */
bool bt54_collect(bt54_dynamic_t* s, uint64_t frame, size_t* due,
                  size_t capacity, size_t* written);
#endif
