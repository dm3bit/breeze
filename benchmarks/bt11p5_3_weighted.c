// SPDX-License-Identifier: MIT
#include "bt11p5_3_weighted.h"

static const uint32_t periods[] = {1, 2, 6, 30};

static void add_load(uint64_t* load, uint32_t p, uint32_t q, uint64_t w)
{
    for (uint32_t f = q; f < 30; f += p) load[f] += w;
}

static uint32_t least_loaded(const uint64_t* load, uint32_t p)
{
    uint64_t best_cost = UINT64_MAX;
    uint32_t best = 0;
    for (uint32_t q = 0; q < p; ++q) {
        uint64_t cost = 0;
        for (uint32_t f = q; f < 30; f += p) cost += load[f];
        if (cost < best_cost) { best_cost = cost; best = q; }
    }
    return best;
}

/* Preserve ordinal phase strides within a block of eight rounds. Only its
 * cyclic rotation may change. Score the actual resulting cycle, not counts. */
static void assign_block(bt51_slot_t* slots, const uint16_t* weights,
                         const uint32_t* indices, uint32_t n, uint32_t p,
                         uint64_t* load)
{
    uint64_t sums[30] = {0};
    for (uint32_t j = 0; j < n; ++j) sums[j % p] += weights[indices[j]];
    uint64_t best_peak = UINT64_MAX, best_range = UINT64_MAX;
    uint32_t best = 0;
    for (uint32_t r = 0; r < p; ++r) {
        uint64_t peak = 0, low = UINT64_MAX;
        for (uint32_t f = 0; f < 30; ++f) {
            uint64_t v = load[f] + sums[(f % p + p - r) % p];
            if (v > peak) peak = v;
            if (v < low) low = v;
        }
        if (peak < best_peak || (peak == best_peak && peak - low < best_range)) {
            best_peak = peak;
            best_range = peak - low;
            best = r;
        }
    }
    for (uint32_t j = 0; j < n; ++j) slots[indices[j]].phase = (j + best) % p;
    for (uint32_t q = 0; q < p; ++q) add_load(load, p, (q + best) % p, sums[q]);
}

bool bt53_assign_weighted(bt51_slot_t* slots, const uint16_t* weights,
                          size_t count, bt53_weighted_policy_t policy)
{
    if (count > UINT32_MAX || (count && (!slots || !weights))) return false;
    if (policy != BT53_WEIGHTED_GREEDY && policy != BT53_WEIGHTED_LOCALITY) return false;
    for (size_t i = 0; i < count; ++i) {
        uint32_t p = slots[i].period;
        if ((p != 1 && p != 2 && p != 6 && p != 30) || !weights[i]) return false;
    }
    /* With N <= UINT32_MAX and uint16 weights, even the sum over all 30
     * frames fits uint64_t. No overflow-prone squared-cost arithmetic. */
    uint64_t load[30] = {0};
    for (size_t g = 0; g < 4; ++g) {
        uint32_t p = periods[g];
        uint32_t indices[BT53_WEIGHTED_BLOCK], n = 0;
        for (size_t i = 0; i < count; ++i) {
            if (slots[i].period != p) continue;
            if (policy == BT53_WEIGHTED_GREEDY) {
                uint32_t q = least_loaded(load, p);
                slots[i].phase = q;
                add_load(load, p, q, weights[i]);
            } else {
                indices[n++] = (uint32_t)i;
                if (n == p * BT53_WEIGHTED_ROUNDS) {
                    assign_block(slots, weights, indices, n, p, load);
                    n = 0;
                }
            }
        }
        if (n) assign_block(slots, weights, indices, n, p, load);
    }
    return true;
}
