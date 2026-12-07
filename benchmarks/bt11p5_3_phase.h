// SPDX-License-Identifier: MIT
#ifndef BT11P5_3_PHASE_H
#define BT11P5_3_PHASE_H
#include "bt11p5_1_schedule.h"
/* Experimental fixed workload periods (1,2,6,30); no heap allocation. */
bool bt53_assign(bt51_slot_t* slots, size_t count, const char* distribution,
                 const char* policy, uint64_t seed);
#endif
