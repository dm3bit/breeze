// SPDX-License-Identifier: MIT
#include "bt11p5_3_recovery.h"

bool bt53_recovery_init(bt53_recovery_t* s, const bt51_slot_t* slots,
    const uint32_t* lateness, size_t count, bt53_recovery_state_t* state,
    bt53_recovery_candidate_t* scratch, size_t workspace_capacity)
{
    if (!s || workspace_capacity < count ||
        count > SIZE_MAX / sizeof(*state) || count > SIZE_MAX / sizeof(*scratch) ||
        (count && (!slots || !lateness || !state || !scratch))) return false;
    for (size_t i = 0; i < count; ++i)
        if (!slots[i].period || slots[i].phase >= slots[i].period) return false;
    for (size_t i = 0; i < count; ++i) state[i] = (bt53_recovery_state_t){0};
    *s = (bt53_recovery_t){.slots = slots, .lateness = lateness,
        .state = state, .scratch = scratch, .count = count};
    return true;
}

/* Find the FIRST nominal deadline strictly after last, not the latest.
 * Compare delta with frame-last before adding: no absolute-frame overflow. */
static bool arrival(const bt53_recovery_t* s, size_t i, uint64_t frame, uint64_t* first)
{
    const bt51_slot_t slot = s->slots[i];
    if (frame < slot.phase) return false;
    if (!s->started || s->last_frame < slot.phase) {
        *first = slot.phase;
        return true;
    }
    const uint64_t delta = slot.period - (s->last_frame - slot.phase) % slot.period;
    if (delta > frame - s->last_frame) return false;
    *first = s->last_frame + delta;
    return true;
}

static bool before(bt53_recovery_candidate_t a, bt53_recovery_candidate_t b)
{
    if (a.slack != b.slack) return a.slack < b.slack;
    if (a.oldest != b.oldest) return a.oldest < b.oldest;
    return a.index < b.index;
}

/* In-place heapsort, deliberately simple reference implementation. No libc
 * qsort workspace or allocations; ascending priority after sorting. */
static void sift(bt53_recovery_candidate_t* a, size_t n, size_t root)
{
    while (root < n / 2) {
        size_t child = root * 2 + 1;
        if (child + 1 < n && before(a[child], a[child + 1])) ++child;
        if (!before(a[root], a[child])) break;
        bt53_recovery_candidate_t t = a[root]; a[root] = a[child]; a[child] = t;
        root = child;
    }
}

static void sort(bt53_recovery_candidate_t* a, size_t n)
{
    for (size_t i = n / 2; i; --i) sift(a, n, i - 1);
    while (n > 1) {
        --n;
        bt53_recovery_candidate_t t = a[0]; a[0] = a[n]; a[n] = t;
        sift(a, n, 0);
    }
}

bool bt53_recovery_collect(bt53_recovery_t* s, uint64_t frame, size_t budget,
    size_t* due, size_t capacity, bt53_recovery_stats_t* stats)
{
    if (!s || !stats || capacity < s->count || (s->count && !due) ||
        (s->started && frame <= s->last_frame)) return false;
    bt53_recovery_stats_t result = {0};
    size_t optional = 0;
    for (size_t i = 0; i < s->count; ++i) {
        bt53_recovery_state_t* p = &s->state[i];
        p->selected = false;
        uint64_t first;
        if (arrival(s, i, frame, &first)) {
            ++result.arrivals;
            if (p->pending) ++result.coalesced;
            else { p->oldest = first; p->pending = true; }
        }
        if (!p->pending) continue;
        const uint64_t age = frame - p->oldest;
        if (age >= s->lateness[i] || frame == UINT64_MAX) {
            p->selected = true;
            ++result.mandatory;
        } else {
            s->scratch[optional++] = (bt53_recovery_candidate_t){
                .index = i, .oldest = p->oldest, .slack = s->lateness[i] - (uint32_t)age};
        }
    }
    size_t take = budget > result.mandatory ? budget - result.mandatory : 0;
    if (take > optional) take = optional;
    if (take && take < optional) sort(s->scratch, optional);
    for (size_t j = 0; j < take; ++j) s->state[s->scratch[j].index].selected = true;
    for (size_t i = 0; i < s->count; ++i) {
        bt53_recovery_state_t* p = &s->state[i];
        if (!p->pending) continue;
        if (!p->selected) { ++result.deferred; continue; }
        const uint64_t age = frame - p->oldest;
        if (age > s->lateness[i]) ++result.violations;
        if (age > result.max_age) result.max_age = age;
        due[result.executed++] = i;
        p->pending = false;
        p->selected = false;
    }
    if (result.executed > budget) result.budget_excess = result.executed - budget;
    s->last_frame = frame;
    s->started = true;
    *stats = result;
    return true;
}
