// SPDX-License-Identifier: MIT
#ifndef BT11P5_3_RECOVERY_REFINED_H
#define BT11P5_3_RECOVERY_REFINED_H
#include "bt11p5_3_recovery_grouped.h"

typedef enum {
    BT53_RECOVERY_BYPASS,
    BT53_RECOVERY_BITMAP,
    BT53_RECOVERY_BULK
} bt53_recovery_refinement_t;

/* Same contract as grouped recovery. Mode is fixed at construction.
 * Owns base and (bitmap/bulk only) zero-initialized selection words. */
typedef struct {
    bt53_recovery_grouped_t base;
    uint64_t* selected;
    size_t word_count;
    bt53_recovery_refinement_t mode;
} bt53_recovery_refined_t;

bool bt53_recovery_refined_init(bt53_recovery_refined_t* s, const bt51_slot_t* slots,
    const uint32_t* lateness, size_t count, bt53_recovery_refinement_t mode);
void bt53_recovery_refined_destroy(bt53_recovery_refined_t* s);
bool bt53_recovery_refined_collect(bt53_recovery_refined_t* s, uint64_t frame,
    size_t budget, size_t* due, size_t capacity, bt53_recovery_stats_t* stats);
#endif
