// SPDX-License-Identifier: MIT
#include "bt11p5_3_phase.h"
#include <string.h>

static const uint32_t periods[] = {1, 2, 6, 30};
static size_t group_of(size_t i, const char* dist)
{
    if (!strcmp(dist, "full")) return 0;
    if (!strcmp(dist, "low")) return 3;
    return i%20 == 0 ? 0 : i%20 < 4 ? 1 : i%20 < 10 ? 2 : 3;
}

static uint64_t random_word(uint64_t x)
{
    x += UINT64_C(0x9e3779b97f4a7c15);
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return x ^ (x >> 31);
}

bool bt53_assign(bt51_slot_t* slots, size_t count, const char* dist,
                 const char* policy, uint64_t seed)
{
    if ((!slots && count) || count > UINT32_MAX || !dist || !policy) return false;
    if (strcmp(dist, "mixed") && strcmp(dist, "full") && strcmp(dist, "low")) return false;
    bool sync = !strcmp(policy, "synchronized");
    bool random = !strcmp(policy, "randomized");
    bool ordinal = !strcmp(policy, "balanced_ordinal");
    bool aware = !strcmp(policy, "load_aware");
    if (!sync && !random && !ordinal && !aware) return false;
    size_t totals[4] = {0}, next[4] = {0};
    uint32_t phase_order[4][30] = {{0}};
    if (aware) {
        uint64_t load[30] = {0};
        for (size_t i = 0; i < count; ++i) ++totals[group_of(i, dist)];
        /* Each full round contributes equally to every frame. Only remainders
         * affect imbalance. Short periods first; choose distinct phases with
         * minimum accumulated load over their occurrences. Ties: low phase. */
        for (size_t g = 0; g < 4; ++g) {
            uint32_t p = periods[g];
            bool used[30] = {false};
            for (uint32_t j = 0; j < p; ++j) {
                uint32_t best = 0;
                uint64_t best_cost = UINT64_MAX;
                for (uint32_t q = 0; q < p; ++q) {
                    if (used[q]) continue;
                    uint64_t cost = 0;
                    for (uint32_t f = q; f < 30; f += p) cost += load[f];
                    if (cost < best_cost) { best_cost = cost; best = q; }
                }
                used[best] = true;
                phase_order[g][j] = best;
                if (j < totals[g] % p)
                    for (uint32_t f = best; f < 30; f += p) ++load[f];
            }
        }
    }
    for (size_t i = 0; i < count; ++i) {
        size_t g = group_of(i, dist);
        uint32_t p = periods[g];
        uint32_t q = (uint32_t)(next[g]++ % p);
        slots[i].period = p;
        slots[i].phase = sync ? 0 : random ? (uint32_t)(random_word(seed + i) % p)
                         : aware ? phase_order[g][q] : q;
    }
    return true;
}
