// SPDX-License-Identifier: MIT
#include "bt11p5_3_recovery_grouped.h"
#include <stdlib.h>

void bt53_recovery_grouped_destroy(bt53_recovery_grouped_t* s)
{
    if (!s) return;
    bt52_destroy(&s->arrivals);
    free(s->oldest);
    free(s->pending);
    free(s->heap);
    *s = (bt53_recovery_grouped_t){0};
}

bool bt53_recovery_grouped_init(bt53_recovery_grouped_t* s, const bt51_slot_t* slots,
    const uint32_t* lateness, size_t count)
{
    if (!s || (count && (!slots || !lateness)) || count > UINT32_MAX ||
        count > SIZE_MAX / sizeof(uint64_t)) return false;
    bt53_recovery_grouped_t t = {.slots = slots, .lateness = lateness};
    if (!bt52_init(&t.arrivals, slots, count)) return false;
    if (count) {
        t.oldest = malloc(count * sizeof(*t.oldest));
        t.pending = calloc(count, sizeof(*t.pending));
        t.heap = malloc(count * sizeof(*t.heap));
        if (!t.oldest || !t.pending || !t.heap) {
            bt53_recovery_grouped_destroy(&t);
            return false;
        }
    }
    *s = t;
    return true;
}

/* Only called for confirmed arrivals. No addition can overflow because the
 * next nominal deadline is known to be <= the current frame. */
static uint64_t first(const bt53_recovery_grouped_t* s, size_t i,
    bool started, uint64_t last)
{
    const bt51_slot_t slot = s->slots[i];
    if (!started || last < slot.phase) return slot.phase;
    return last + (slot.period - (last - slot.phase) % slot.period);
}

/* Compare mathematical deadlines in 65 bits: carry then low word.
 * Saturating to UINT64_MAX would incorrectly tie distinct optional deadlines. */
static bool before(const bt53_recovery_grouped_t* s, uint32_t a, uint32_t b)
{
    const uint64_t x = s->oldest[a], y = s->oldest[b];
    const uint64_t dx = x + s->lateness[a], dy = y + s->lateness[b];
    const bool cx = dx < x, cy = dy < y;
    if (cx != cy) return !cx;
    if (dx != dy) return dx < dy;
    if (x != y) return x < y;
    return a < b;
}

static void push(bt53_recovery_grouped_t* s, uint32_t i)
{
    size_t pos = s->heap_count++;
    while (pos) {
        const size_t parent = (pos - 1) / 2;
        if (!before(s, i, s->heap[parent])) break;
        s->heap[pos] = s->heap[parent];
        pos = parent;
    }
    s->heap[pos] = i;
}

static uint32_t pop(bt53_recovery_grouped_t* s)
{
    const uint32_t result = s->heap[0];
    const uint32_t value = s->heap[--s->heap_count];
    if (s->heap_count) {
        size_t pos = 0;
        while (pos < s->heap_count / 2) {
            size_t child = pos * 2 + 1;
            if (child + 1 < s->heap_count && before(s, s->heap[child+1], s->heap[child])) ++child;
            if (!before(s, s->heap[child], value)) break;
            s->heap[pos] = s->heap[child];
            pos = child;
        }
        s->heap[pos] = value;
    }
    return result;
}

static void account(bt53_recovery_stats_t* r, uint64_t age, uint32_t late, uint64_t frame)
{
    if (age >= late || frame == UINT64_MAX) ++r->mandatory;
    if (age > late) ++r->violations;
    if (age > r->max_age) r->max_age = age;
}

static void sift_indices(size_t* a, size_t n, size_t root)
{
    const size_t value = a[root];
    while (root < n / 2) {
        size_t child = root * 2 + 1;
        if (child + 1 < n && a[child] < a[child+1]) ++child;
        if (value >= a[child]) break;
        a[root] = a[child];
        root = child;
    }
    a[root] = value;
}

static void sort_indices(size_t* a, size_t n)
{
    for (size_t i = n / 2; i; --i) sift_indices(a, n, i-1);
    while (n > 1) {
        --n;
        const size_t t = a[n]; a[n] = a[0]; a[0] = t;
        sift_indices(a, n, 0);
    }
}

bool bt53_recovery_grouped_collect(bt53_recovery_grouped_t* s, uint64_t frame,
    size_t budget, size_t* due, size_t capacity, bt53_recovery_stats_t* stats)
{
    if (!s || !stats || capacity < s->arrivals.count || (s->arrivals.count && !due) ||
        (s->arrivals.started && frame <= s->arrivals.last_frame)) return false;
    const bool started = s->arrivals.started;
    const uint64_t last = s->arrivals.last_frame;
    bt53_recovery_stats_t r = {0};
    if (!bt52_collect(&s->arrivals, frame, due, capacity, &r.arrivals, BT52_ORDERED_SMALL)) return false;
    if (!s->heap_count && (r.arrivals <= budget || frame == UINT64_MAX)) {
        /* Common path: no pending-state reads/writes or priority operations. */
        r.executed = r.arrivals;
        for (size_t j = 0; j < r.arrivals; ++j) {
            const size_t i = due[j];
            const uint64_t age = started && frame - last == 1 ? 0 : frame - first(s, i, started, last);
            account(&r, age, s->lateness[i], frame);
        }
    } else {
        /* Reuse the output array for arrivals, then for admitted indices. */
        for (size_t j = 0; j < r.arrivals; ++j) {
            const size_t i = due[j];
            if (s->pending[i]) { ++r.coalesced; continue; }
            s->pending[i] = 1;
            s->oldest[i] = first(s, i, started, last);
            push(s, (uint32_t)i);
        }
        while (s->heap_count) {
            const uint32_t i = s->heap[0];
            const uint64_t age = frame - s->oldest[i];
            if (age < s->lateness[i] && frame != UINT64_MAX && r.executed >= budget) break;
            due[r.executed++] = pop(s);
            s->pending[i] = 0;
            account(&r, age, s->lateness[i], frame);
        }
        if (r.executed == s->arrivals.count) {
            for (size_t i = 0; i < r.executed; ++i) due[i] = i;
        } else sort_indices(due, r.executed);
    }
    r.deferred = s->heap_count;
    if (r.executed > budget) r.budget_excess = r.executed - budget;
    *stats = r;
    return true;
}
