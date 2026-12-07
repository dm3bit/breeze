// SPDX-License-Identifier: MIT
#include "bt11p5_3_recovery_refined.h"
#include <stdlib.h>

void bt53_recovery_refined_destroy(bt53_recovery_refined_t* s)
{
    if (!s) return;
    bt53_recovery_grouped_destroy(&s->base);
    free(s->selected);
    *s = (bt53_recovery_refined_t){0};
}

bool bt53_recovery_refined_init(bt53_recovery_refined_t* s, const bt51_slot_t* slots,
    const uint32_t* lateness, size_t count, bt53_recovery_refinement_t mode)
{
    if (!s || (mode != BT53_RECOVERY_BYPASS && mode != BT53_RECOVERY_BITMAP &&
        mode != BT53_RECOVERY_BULK)) return false;
    bt53_recovery_refined_t t = {.mode = mode};
    if (!bt53_recovery_grouped_init(&t.base, slots, lateness, count)) return false;
    if (mode != BT53_RECOVERY_BYPASS && count) {
        t.word_count = count / 64 + (count % 64 != 0);
        t.selected = calloc(t.word_count, sizeof(*t.selected));
        if (!t.selected) { bt53_recovery_refined_destroy(&t); return false; }
    }
    *s = t;
    return true;
}

/* The original collector is kept byte-for-byte as a benchmark control.
 * These small helpers mirror its arithmetic and priority contract. */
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

static void sift_pending(bt53_recovery_grouped_t* s, size_t pos, uint32_t value)
{
    while (pos < s->heap_count / 2) {
        size_t child = pos * 2 + 1;
        if (child + 1 < s->heap_count && before(s, s->heap[child+1], s->heap[child])) ++child;
        if (!before(s, s->heap[child], value)) break;
        s->heap[pos] = s->heap[child];
        pos = child;
    }
    s->heap[pos] = value;
}

static uint32_t pop(bt53_recovery_grouped_t* s)
{
    const uint32_t result = s->heap[0];
    const uint32_t value = s->heap[--s->heap_count];
    if (s->heap_count) sift_pending(s, 0, value);
    return result;
}

static void heapify(bt53_recovery_grouped_t* s)
{
    for (size_t i = s->heap_count / 2; i; --i)
        sift_pending(s, i-1, s->heap[i-1]);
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

/* Portable count of trailing zero bits, for a nonzero word. */
static unsigned low_bit(uint64_t x)
{
    unsigned n = 0;
    if (!(x & UINT64_C(0xffffffff))) { n += 32; x >>= 32; }
    if (!(x & UINT64_C(0xffff))) { n += 16; x >>= 16; }
    if (!(x & UINT64_C(0xff))) { n += 8; x >>= 8; }
    if (!(x & UINT64_C(0xf))) { n += 4; x >>= 4; }
    if (!(x & UINT64_C(3))) { n += 2; x >>= 2; }
    if (!(x & UINT64_C(1))) ++n;
    return n;
}

static void bitmap_order(bt53_recovery_refined_t* refined, size_t* due, size_t n)
{
    for (size_t j = 0; j < n; ++j) {
        const size_t i = due[j];
        refined->selected[i / 64] |= UINT64_C(1) << (i % 64);
    }
    size_t out = 0;
    for (size_t w = 0; w < refined->word_count; ++w) {
        uint64_t bits = refined->selected[w];
        refined->selected[w] = 0;
        while (bits) {
            due[out++] = w * 64 + low_bit(bits);
            bits &= bits - 1;
        }
    }
}

bool bt53_recovery_refined_collect(bt53_recovery_refined_t* refined, uint64_t frame,
    size_t budget, size_t* due, size_t capacity, bt53_recovery_stats_t* stats)
{
    if (!refined) return false;
    bt53_recovery_grouped_t* s = &refined->base;
    if (!stats || capacity < s->arrivals.count || (s->arrivals.count && !due) ||
        (s->arrivals.started && frame <= s->arrivals.last_frame)) return false;
    const bool started = s->arrivals.started;
    const uint64_t last = s->arrivals.last_frame;
    const bool consecutive = started && frame - last == 1;
    bt53_recovery_stats_t r = {0};
    if (!bt52_collect(&s->arrivals, frame, due, capacity, &r.arrivals, BT52_ORDERED_SMALL)) return false;
    if (!s->heap_count && (r.arrivals <= budget || frame == UINT64_MAX)) {
        r.executed = r.arrivals;
        for (size_t j = 0; j < r.arrivals; ++j) {
            const size_t i = due[j];
            const uint64_t age = consecutive ? 0 : frame - first(s, i, started, last);
            account(&r, age, s->lateness[i], frame);
        }
    } else {
        const size_t old_heap_count = s->heap_count;
        const bool bulk = refined->mode == BT53_RECOVERY_BULK;
        /* Compact the sorted arrival list in place. The write cursor never
         * passes the read cursor. Previously pending arrivals retain priority. */
        for (size_t j = 0; j < r.arrivals; ++j) {
            const size_t i = due[j];
            if (s->pending[i]) { ++r.coalesced; continue; }
            const uint64_t oldest = consecutive ? frame : first(s, i, started, last);
            const uint64_t age = frame - oldest;
            if (age >= s->lateness[i] || frame == UINT64_MAX) {
                due[r.executed++] = i;
                account(&r, age, s->lateness[i], frame);
            } else {
                s->pending[i] = 1;
                s->oldest[i] = oldest;
                if (bulk) s->heap[s->heap_count++] = (uint32_t)i;
                else push(s, (uint32_t)i);
            }
        }
        if (bulk && s->heap_count != old_heap_count) heapify(s);
        const size_t immediate = r.executed;
        /* All new mandatory work is already counted. The minimum heap
         * guarantees existing mandatory work precedes any optional work. */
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
        } else if (r.executed != immediate && r.executed > 1) {
            if (refined->mode == BT53_RECOVERY_BYPASS) sort_indices(due, r.executed);
            else bitmap_order(refined, due, r.executed);
        }
    }
    r.deferred = s->heap_count;
    if (r.executed > budget) r.budget_excess = r.executed - budget;
    *stats = r;
    return true;
}
