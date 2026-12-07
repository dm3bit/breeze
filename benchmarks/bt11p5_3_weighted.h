// SPDX-License-Identifier: MIT
#ifndef BT11P5_3_WEIGHTED_H
#define BT11P5_3_WEIGHTED_H
#include "bt11p5_1_schedule.h"
#define BT53_WEIGHTED_ROUNDS 8u
#define BT53_WEIGHTED_BLOCK (30u * BT53_WEIGHTED_ROUNDS)
typedef enum {
    BT53_WEIGHTED_GREEDY,
    BT53_WEIGHTED_LOCALITY
} bt53_weighted_policy_t;
/* Modify phases only. Periods must be 1, 2, 6 or 30; weights positive.
 * Arrays must not overlap. Invalid input leaves slots unchanged.
 * No allocation or retained metadata. Fixed harmonic 30-frame cycle. */
bool bt53_assign_weighted(bt51_slot_t* slots, const uint16_t* weights,
                          size_t count, bt53_weighted_policy_t policy);
#endif
