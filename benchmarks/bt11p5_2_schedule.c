// SPDX-License-Identifier: MIT
#include "bt11p5_2_schedule.h"
#include <stdlib.h>

typedef struct {
    uint32_t period, phase, index;
} entry_t;

static int compare_entry(const void* a, const void* b)
{
    const entry_t* x = a;
    const entry_t* y = b;
    if (x->period != y->period) return x->period < y->period ? -1 : 1;
    if (x->phase != y->phase) return x->phase < y->phase ? -1 : 1;
    return (x->index > y->index) - (x->index < y->index);
}

static void* allocate(size_t n, size_t size)
{
    if (n > (size_t)PTRDIFF_MAX / size) return NULL;
    return malloc(n * size);
}

void bt52_destroy(bt52_schedule_t* s)
{
    if (!s) return;
    free(s->groups);
    free(s->buckets);
    free(s->indices);
    free(s->heap);
    *s = (bt52_schedule_t){0};
}

bool bt52_init(bt52_schedule_t* s, const bt51_slot_t* slots, size_t count)
{
    if (!s || count > UINT32_MAX || (count && !slots)) return false;
    bt52_schedule_t t = {.count = count};
    if (!count) {
        *s = t;
        return true;
    }
    entry_t* entries = allocate(count, sizeof(*entries));
    if (!entries) return false;
    for (size_t i = 0; i < count; ++i) {
        if (!slots[i].period || slots[i].phase >= slots[i].period) goto fail;
        entries[i] = (entry_t){slots[i].period, slots[i].phase, (uint32_t)i};
    }
    qsort(entries, count, sizeof(*entries), compare_entry);
    for (size_t i = 0; i < count; ++i) {
        if (!i || entries[i].period != entries[i-1].period) {
            ++t.group_count;
            ++t.bucket_count;
        } else if (entries[i].phase != entries[i-1].phase) {
            ++t.bucket_count;
        }
    }
    t.groups = allocate(t.group_count, sizeof(*t.groups));
    t.buckets = allocate(t.bucket_count, sizeof(*t.buckets));
    t.indices = allocate(count, sizeof(*t.indices));
    t.heap = allocate(t.bucket_count, sizeof(*t.heap));
    if (!t.groups || !t.buckets || !t.indices || !t.heap) goto fail;
    size_t g = 0, b = 0;
    for (size_t i = 0; i < count; ++i) {
        const entry_t e = entries[i];
        const bool new_group = !i || e.period != entries[i-1].period;
        if (new_group) {
            t.groups[g++] = (bt52_group_t){e.period, (uint32_t)b, 0};
        }
        if (new_group || e.phase != entries[i-1].phase) {
            t.buckets[b++] = (bt52_bucket_t){e.phase, (uint32_t)i, 0};
            ++t.groups[g-1].bucket_count;
        }
        ++t.buckets[b-1].count;
        t.indices[i] = e.index;
    }
    free(entries);
    *s = t;
    return true;
fail:
    free(entries);
    bt52_destroy(&t);
    return false;
}

/* First occupied phase >= key. key may equal the period. */
static size_t lower_bound(const bt52_schedule_t* s, bt52_group_t g, uint32_t key)
{
    size_t lo = g.first_bucket, hi = lo + g.bucket_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (s->buckets[mid].phase < key) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

static void select_range(bt52_schedule_t* s, bt52_group_t g, uint32_t lo,
                         uint32_t hi, bt52_order_t order, size_t* due,
                         size_t* n, size_t* heap_count)
{
    const size_t end = lower_bound(s, g, hi);
    for (size_t i = lower_bound(s, g, lo); i < end; ++i) {
        const bt52_bucket_t b = s->buckets[i];
        const uint32_t stop = b.offset + b.count;
        if (order == BT52_DIRECT) {
            for (uint32_t j = b.offset; j < stop; ++j) due[(*n)++] = s->indices[j];
        } else {
            s->heap[(*heap_count)++] = (bt52_cursor_t){b.offset, stop};
        }
    }
}

static void sift_down(bt52_schedule_t* s, size_t root, size_t count)
{
    const bt52_cursor_t value = s->heap[root];
    while (root < count / 2) {
        size_t child = root * 2 + 1;
        if (child + 1 < count &&
            s->indices[s->heap[child+1].next] < s->indices[s->heap[child].next]) {
            ++child;
        }
        if (s->indices[value.next] <= s->indices[s->heap[child].next]) break;
        s->heap[root] = s->heap[child];
        root = child;
    }
    s->heap[root] = value;
}

/* Runs are nonempty, sorted and disjoint. The small merge needs no new storage. */
static void emit_run(const bt52_schedule_t* s, bt52_cursor_t run, size_t* due, size_t* n)
{
    for (uint32_t j = run.next; j < run.end; ++j) due[(*n)++] = s->indices[j];
}

static void merge_small(bt52_schedule_t* s, size_t count, size_t* due, size_t* n)
{
    uint32_t heads[4];
    for (size_t i = 0; i < count; ++i) heads[i] = s->indices[s->heap[i].next];
    while (count > 1) {
        size_t best = 0;
        for (size_t i = 1; i < count; ++i) {
            if (heads[i] < heads[best]) best = i;
        }
        due[(*n)++] = heads[best];
        if (++s->heap[best].next == s->heap[best].end) {
            --count;
            s->heap[best] = s->heap[count];
            heads[best] = heads[count];
        } else {
            heads[best] = s->indices[s->heap[best].next];
        }
    }
    if (count) emit_run(s, s->heap[0], due, n);
}

bool bt52_collect(bt52_schedule_t* s, uint64_t frame, size_t* due,
                  size_t capacity, size_t* written, bt52_order_t order)
{
    if (!s || !written || capacity < s->count || (s->count && !due) ||
        (s->started && frame <= s->last_frame) ||
        (order != BT52_ORDERED && order != BT52_DIRECT &&
         order != BT52_ORDERED_FAST && order != BT52_ORDERED_SMALL)) return false;
    size_t n = 0, heap_count = 0;
    for (size_t i = 0; i < s->group_count; ++i) {
        const bt52_group_t g = s->groups[i];
        const uint32_t p = g.period;
        if (!s->started) {
            const uint32_t hi = frame >= p - 1u ? p : (uint32_t)frame + 1u;
            select_range(s, g, 0, hi, order, due, &n, &heap_count);
        } else if (frame - s->last_frame >= p) {
            select_range(s, g, 0, p, order, due, &n, &heap_count);
        } else {
            /* last_frame < frame, so adding one cannot overflow. */
            const uint32_t lo = (uint32_t)((s->last_frame + 1u) % p);
            const uint32_t hi = (uint32_t)(frame % p) + 1u;
            if (lo < hi) {
                select_range(s, g, lo, hi, order, due, &n, &heap_count);
            } else {
                select_range(s, g, 0, hi, order, due, &n, &heap_count);
                select_range(s, g, lo, p, order, due, &n, &heap_count);
            }
        }
    }
    if (order == BT52_ORDERED_FAST || order == BT52_ORDERED_SMALL) {
        if (heap_count == 1) {
            emit_run(s, s->heap[0], due, &n);
            heap_count = 0;
        } else if (heap_count > 1) {
            size_t total = 0;
            for (size_t i = 0; i < heap_count; ++i) {
                total += s->heap[i].end - s->heap[i].next;
            }
            if (total == s->count) {
                for (size_t i = 0; i < total; ++i) due[n++] = i;
                heap_count = 0;
            } else if (order == BT52_ORDERED_SMALL && heap_count <= 4) {
                merge_small(s, heap_count, due, &n);
                heap_count = 0;
            }
        }
    }
    /* Bottom-up heap construction, then merge the selected sorted runs. */
    for (size_t i = heap_count / 2; i > 0; --i) sift_down(s, i-1, heap_count);
    while (heap_count) {
        due[n++] = s->indices[s->heap[0].next++];
        if (s->heap[0].next == s->heap[0].end) {
            s->heap[0] = s->heap[--heap_count];
        }
        if (heap_count) sift_down(s, 0, heap_count);
    }
    s->last_frame = frame;
    s->started = true;
    *written = n;
    return true;
}
