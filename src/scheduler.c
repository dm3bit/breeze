// SPDX-License-Identifier: MIT
#include "breeze.h"
#include "allocation.h"
#include <string.h>

typedef struct { uint32_t phase, offset, count; } schedule_bucket_t;
typedef struct { uint32_t period, first_bucket, bucket_count; } schedule_group_t;
typedef struct { uint32_t next, end; } schedule_cursor_t;

struct breeze_scheduler {
    breeze_allocator_t allocator;
    size_t count, group_count, bucket_count;
    uint64_t last_frame;
    bool started, dynamic;
    schedule_group_t* groups;
    /* Static CSR and merge scratch. */
    schedule_bucket_t* buckets;
    uint32_t* indices;
    schedule_cursor_t* heap;
    /* Dynamic bitmaps and membership. */
    size_t words, membership_width;
    uint64_t* bits;
    void* membership;
    size_t* populations;
    const uint64_t** active;
    /* Optional contiguous awake/requested bitmaps. */
    uint64_t* wake;
};

static bool array_fits(size_t n, size_t width)
{
    return n <= (size_t)PTRDIFF_MAX / width;
}

static void* array_allocate(breeze_scheduler_t* s, size_t n, size_t width)
{
    return n && array_fits(n, width) ? breeze_allocate(&s->allocator, n * width) : NULL;
}

typedef struct {
    uint32_t period, phase, index;
} entry_t;

static bool entry_less(entry_t a, entry_t b)
{
    if (a.period != b.period) {
        return a.period < b.period;
    }
    if (a.phase != b.phase) {
        return a.phase < b.phase;
    }
    return a.index < b.index;
}

/* In-place construction sort; no hidden libc sort allocations. */
static void sift_entry(entry_t* entries, size_t root, size_t count)
{
    const entry_t value = entries[root];
    while (root < count / 2) {
        size_t child = root * 2 + 1;
        if (child + 1 < count && entry_less(entries[child], entries[child + 1])) {
            ++child;
        }
        if (!entry_less(value, entries[child])) {
            break;
        }
        entries[root] = entries[child];
        root = child;
    }
    entries[root] = value;
}

static void sort_entries(entry_t* entries, size_t count)
{
    for (size_t i = count / 2; i > 0; --i) {
        sift_entry(entries, i - 1, count);
    }
    while (count > 1) {
        --count;
        const entry_t value = entries[count];
        entries[count] = entries[0];
        entries[0] = value;
        sift_entry(entries, 0, count);
    }
}

static breeze_error_t init_static(breeze_scheduler_t* s, const breeze_schedule_slot_t* slots)
{
    const size_t count = s->count;
    if (!count) return BREEZE_ERROR_NONE;
    entry_t* entries = array_allocate(s, count, sizeof(*entries));
    if (!entries) return BREEZE_ERROR_OUT_OF_MEMORY;
    for (size_t i = 0; i < count; ++i) {
        entries[i] = (entry_t){slots[i].period, slots[i].phase, (uint32_t)i};
    }
    sort_entries(entries, count);
    for (size_t i = 0; i < count; ++i) {
        if (!i || entries[i].period != entries[i-1].period) {
            ++s->group_count;
            ++s->bucket_count;
        } else if (entries[i].phase != entries[i-1].phase) {
            ++s->bucket_count;
        }
    }
    s->groups = array_allocate(s, s->group_count, sizeof(*s->groups));
    s->buckets = array_allocate(s, s->bucket_count, sizeof(*s->buckets));
    s->indices = array_allocate(s, count, sizeof(*s->indices));
    s->heap = array_allocate(s, s->bucket_count, sizeof(*s->heap));
    if (!s->groups || !s->buckets || !s->indices || !s->heap) {
        breeze_deallocate(&s->allocator, entries, count * sizeof(*entries));
        return BREEZE_ERROR_OUT_OF_MEMORY;
    }
    size_t g = 0, b = 0;
    for (size_t i = 0; i < count; ++i) {
        const entry_t e = entries[i];
        const bool new_group = !i || e.period != entries[i-1].period;
        if (new_group) s->groups[g++] = (schedule_group_t){e.period, (uint32_t)b, 0};
        if (new_group || e.phase != entries[i-1].phase) {
            s->buckets[b++] = (schedule_bucket_t){e.phase, (uint32_t)i, 0};
            ++s->groups[g-1].bucket_count;
        }
        ++s->buckets[b-1].count;
        s->indices[i] = e.index;
    }
    breeze_deallocate(&s->allocator, entries, count * sizeof(*entries));
    return BREEZE_ERROR_NONE;
}

/* First occupied phase >= key. key may equal the period. */
static size_t lower_bound(const breeze_scheduler_t* s, schedule_group_t g, uint32_t key)
{
    size_t lo = g.first_bucket, hi = lo + g.bucket_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (s->buckets[mid].phase < key) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

static void select_range(breeze_scheduler_t* s, schedule_group_t g, uint32_t lo,
                         uint32_t hi, breeze_schedule_order_t order, size_t* due,
                         size_t* n, size_t* heap_count)
{
    const size_t end = lower_bound(s, g, hi);
    for (size_t i = lower_bound(s, g, lo); i < end; ++i) {
        const schedule_bucket_t b = s->buckets[i];
        const uint32_t stop = b.offset + b.count;
        if (order == BREEZE_SCHEDULE_DIRECT) {
            for (uint32_t j = b.offset; j < stop; ++j) due[(*n)++] = s->indices[j];
        } else {
            s->heap[(*heap_count)++] = (schedule_cursor_t){b.offset, stop};
        }
    }
}

static void sift_down(breeze_scheduler_t* s, size_t root, size_t count)
{
    const schedule_cursor_t value = s->heap[root];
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
static void emit_run(const breeze_scheduler_t* s, schedule_cursor_t run, size_t* due, size_t* n)
{
    for (uint32_t j = run.next; j < run.end; ++j) due[(*n)++] = s->indices[j];
}

static void merge_small(breeze_scheduler_t* s, size_t count, size_t* due, size_t* n)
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

static size_t collect_static(
    breeze_scheduler_t* s, uint64_t frame, size_t* due, breeze_schedule_order_t order
)
{
    size_t n = 0, heap_count = 0;
    for (size_t i = 0; i < s->group_count; ++i) {
        const schedule_group_t g = s->groups[i];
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
    if (order == BREEZE_SCHEDULE_ORDERED) {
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
            } else if (heap_count <= 4) {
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
    return n;
}

static size_t find_group(const breeze_scheduler_t* s, uint32_t period)
{
    /* Typically only a handful of AI LOD frequencies. */
    for (size_t g = 0; g < s->group_count; ++g) {
        if (s->groups[g].period == period) return g;
    }
    return s->group_count;
}

static uint32_t membership(const breeze_scheduler_t* s, size_t i)
{
    return s->membership_width == 1 ? ((const uint8_t*)s->membership)[i]
                                    : ((const uint32_t*)s->membership)[i];
}

static void insert(breeze_scheduler_t* s, size_t i, uint32_t b)
{
    s->bits[(size_t)b * s->words + i / 64] |= UINT64_C(1) << (i % 64);
    if (s->membership_width == 1) ((uint8_t*)s->membership)[i] = (uint8_t)b;
    else ((uint32_t*)s->membership)[i] = b;
    ++s->populations[b];
}

static breeze_error_t init_dynamic(
    breeze_scheduler_t* s, const breeze_schedule_slot_t* slots,
    const uint32_t* periods, size_t period_count
)
{
    s->group_count = period_count;
    if (period_count > UINT32_MAX || !array_fits(period_count, sizeof(*s->groups))) return BREEZE_ERROR_OVERFLOW;
    for (size_t g = 0; g < period_count; ++g) {
        if (!periods[g]) return BREEZE_ERROR_INVALID_ARGUMENT;
        for (size_t j = 0; j < g; ++j) {
            if (periods[j] == periods[g]) return BREEZE_ERROR_INVALID_ARGUMENT;
        }
        if (periods[g] > UINT32_MAX - s->bucket_count) return BREEZE_ERROR_OVERFLOW;
        s->bucket_count += periods[g];
    }
    s->words = s->count / 64 + (s->count % 64 != 0);
    s->membership_width = s->bucket_count <= 256 ? sizeof(uint8_t) : sizeof(uint32_t);
    if (!array_fits(s->bucket_count, sizeof(*s->populations)) ||
        !array_fits(s->bucket_count, sizeof(*s->active)) ||
        !array_fits(s->count, s->membership_width) ||
        (s->words && s->bucket_count > (size_t)PTRDIFF_MAX / sizeof(*s->bits) / s->words)) {
        return BREEZE_ERROR_OVERFLOW;
    }
    s->groups = array_allocate(s, period_count, sizeof(*s->groups));
    if (period_count && !s->groups) return BREEZE_ERROR_OUT_OF_MEMORY;
    uint32_t offset = 0;
    for (size_t g = 0; g < period_count; ++g) {
        s->groups[g] = (schedule_group_t){periods[g], offset, periods[g]};
        offset += periods[g];
    }
    for (size_t i = 0; i < s->count; ++i) {
        if (find_group(s, slots[i].period) == period_count) return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    if (!s->count) return BREEZE_ERROR_NONE;
    s->bits = array_allocate(s, s->bucket_count * s->words, sizeof(*s->bits));
    s->membership = array_allocate(s, s->count, s->membership_width);
    s->populations = array_allocate(s, s->bucket_count, sizeof(*s->populations));
    s->active = array_allocate(s, s->bucket_count, sizeof(*s->active));
    if (!s->bits || !s->membership || !s->populations || !s->active) return BREEZE_ERROR_OUT_OF_MEMORY;
    memset(s->bits, 0, s->bucket_count * s->words * sizeof(*s->bits));
    memset(s->populations, 0, s->bucket_count * sizeof(*s->populations));
    for (size_t i = 0; i < s->count; ++i) {
        const size_t g = find_group(s, slots[i].period);
        insert(s, i, s->groups[g].first_bucket + slots[i].phase);
    }
    return BREEZE_ERROR_NONE;
}

void breeze_scheduler_destroy(breeze_scheduler_t* s)
{
    if (!s) return;
    const breeze_allocator_t a = s->allocator;
    breeze_deallocate(&a, s->groups, s->group_count * sizeof(*s->groups));
    breeze_deallocate(&a, s->buckets, s->bucket_count * sizeof(*s->buckets));
    breeze_deallocate(&a, s->indices, s->count * sizeof(*s->indices));
    breeze_deallocate(&a, s->heap, s->bucket_count * sizeof(*s->heap));
    breeze_deallocate(&a, s->bits, s->bucket_count * s->words * sizeof(*s->bits));
    breeze_deallocate(&a, s->membership, s->count * s->membership_width);
    breeze_deallocate(&a, s->populations, s->bucket_count * sizeof(*s->populations));
    breeze_deallocate(&a, s->active, s->bucket_count * sizeof(*s->active));
    breeze_deallocate(&a, s->wake, s->words * 2 * sizeof(*s->wake));
    breeze_deallocate(&a, s, sizeof(*s));
}

static breeze_error_t create_scheduler(
    const breeze_schedule_slot_t* slots, size_t count, const uint32_t* periods,
    size_t period_count, bool dynamic, const breeze_allocator_t* allocator,
    breeze_scheduler_t** out
)
{
    if (!out || (count && !slots) || (period_count && !periods) ||
        (allocator && !breeze_allocator_is_valid(allocator))) return BREEZE_ERROR_INVALID_ARGUMENT;
    if (count > UINT32_MAX || !array_fits(count, sizeof(*slots)) ||
        !array_fits(count, sizeof(size_t)) || (!dynamic && !array_fits(count, sizeof(entry_t)))) {
        return BREEZE_ERROR_OVERFLOW;
    }
    for (size_t i = 0; i < count; ++i) {
        if (!slots[i].period || slots[i].phase >= slots[i].period) return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    const breeze_allocator_t a = allocator ? *allocator : breeze_allocator_default();
    breeze_scheduler_t* s = breeze_allocate(&a, sizeof(*s));
    if (!s) return BREEZE_ERROR_OUT_OF_MEMORY;
    *s = (breeze_scheduler_t){.allocator = a, .count = count, .dynamic = dynamic};
    const breeze_error_t error = dynamic ? init_dynamic(s, slots, periods, period_count)
                                         : init_static(s, slots);
    if (error != BREEZE_ERROR_NONE) {
        breeze_scheduler_destroy(s);
        return error;
    }
    *out = s;
    return BREEZE_ERROR_NONE;
}

breeze_error_t breeze_scheduler_create_static(
    const breeze_schedule_slot_t* slots, size_t count,
    const breeze_allocator_t* allocator, breeze_scheduler_t** out
)
{
    return create_scheduler(slots, count, NULL, 0, false, allocator, out);
}

breeze_error_t breeze_scheduler_create_dynamic(
    const breeze_schedule_slot_t* slots, size_t count, const uint32_t* periods,
    size_t period_count, const breeze_allocator_t* allocator, breeze_scheduler_t** out
)
{
    return create_scheduler(slots, count, periods, period_count, true, allocator, out);
}

breeze_error_t breeze_schedule_balance(
    breeze_schedule_slot_t* slots, size_t count, const breeze_allocator_t* allocator
)
{
    if ((count && !slots) || (allocator && !breeze_allocator_is_valid(allocator))) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    if (count > UINT32_MAX || !array_fits(count, sizeof(entry_t))) return BREEZE_ERROR_OVERFLOW;
    for (size_t i = 0; i < count; ++i) {
        if (!slots[i].period) return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    if (!count) return BREEZE_ERROR_NONE;
    const breeze_allocator_t a = allocator ? *allocator : breeze_allocator_default();
    entry_t* entries = breeze_allocate(&a, count * sizeof(*entries));
    if (!entries) return BREEZE_ERROR_OUT_OF_MEMORY;
    for (size_t i = 0; i < count; ++i) entries[i] = (entry_t){slots[i].period, 0, (uint32_t)i};
    sort_entries(entries, count);
    uint32_t ordinal = 0;
    for (size_t i = 0; i < count; ++i) {
        if (!i || entries[i].period != entries[i-1].period) ordinal = 0;
        slots[entries[i].index].phase = ordinal++ % entries[i].period;
    }
    breeze_deallocate(&a, entries, count * sizeof(*entries));
    return BREEZE_ERROR_NONE;
}

breeze_error_t breeze_scheduler_get(
    const breeze_scheduler_t* s, size_t slot, breeze_schedule_slot_t* frequency
)
{
    if (!s || !s->dynamic || slot >= s->count || !frequency) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    const uint32_t bucket = membership(s, slot);
    /* Group offsets are strictly increasing, even for unsorted periods.
     * Find the last group whose first bucket is <= membership. */
    size_t lo = 0, hi = s->group_count;
    while (hi - lo > 1) {
        const size_t mid = lo + (hi - lo) / 2;
        if (s->groups[mid].first_bucket <= bucket) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    const schedule_group_t group = s->groups[lo];
    *frequency = (breeze_schedule_slot_t){group.period, bucket - group.first_bucket};
    return BREEZE_ERROR_NONE;
}

static bool can_set(const breeze_scheduler_t* s, size_t slot)
{
    return s && s->dynamic && slot < s->count && !(s->started && s->last_frame == UINT64_MAX);
}

breeze_error_t breeze_scheduler_enable_wake(breeze_scheduler_t* s)
{
    if (!s || !s->dynamic || (s->started && s->last_frame == UINT64_MAX)) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    if (s->wake || !s->words) return BREEZE_ERROR_NONE;
    if (!array_fits(s->words, 2 * sizeof(*s->wake))) return BREEZE_ERROR_OVERFLOW;
    uint64_t* wake = array_allocate(s, s->words, 2 * sizeof(*wake));
    if (!wake) return BREEZE_ERROR_OUT_OF_MEMORY;
    for (size_t w = 0; w < s->words; ++w) wake[w] = UINT64_MAX;
    if (s->count % 64) wake[s->words - 1] = (UINT64_C(1) << (s->count % 64)) - 1;
    memset(wake + s->words, 0, s->words * sizeof(*wake));
    s->wake = wake;
    return BREEZE_ERROR_NONE;
}

breeze_error_t breeze_scheduler_set_awake(breeze_scheduler_t* s, size_t slot, bool awake)
{
    if (!can_set(s, slot) || !s->wake) return BREEZE_ERROR_INVALID_ARGUMENT;
    const uint64_t mask = UINT64_C(1) << (slot % 64);
    if (awake) s->wake[slot / 64] |= mask;
    else s->wake[slot / 64] &= ~mask;
    return BREEZE_ERROR_NONE;
}

breeze_error_t breeze_scheduler_request(breeze_scheduler_t* s, size_t slot)
{
    if (!can_set(s, slot) || !s->wake) return BREEZE_ERROR_INVALID_ARGUMENT;
    s->wake[s->words + slot / 64] |= UINT64_C(1) << (slot % 64);
    return BREEZE_ERROR_NONE;
}

static void move_slot(breeze_scheduler_t* s, size_t slot, uint32_t b)
{
    const uint32_t old = membership(s, slot);
    if (old == b) return;
    s->bits[(size_t)old * s->words + slot / 64] &= ~(UINT64_C(1) << (slot % 64));
    --s->populations[old];
    insert(s, slot, b);
}

breeze_error_t breeze_scheduler_set(
    breeze_scheduler_t* s, size_t slot, breeze_schedule_slot_t frequency
)
{
    if (!can_set(s, slot) || frequency.phase >= frequency.period) return BREEZE_ERROR_INVALID_ARGUMENT;
    const size_t g = find_group(s, frequency.period);
    if (g == s->group_count) return BREEZE_ERROR_INVALID_ARGUMENT;
    move_slot(s, slot, s->groups[g].first_bucket + frequency.phase);
    return BREEZE_ERROR_NONE;
}

static inline breeze_error_t set_period(
    breeze_scheduler_t* s, size_t slot, uint32_t period, bool* changed
)
{
    if (!can_set(s, slot)) return BREEZE_ERROR_INVALID_ARGUMENT;
    const size_t g = find_group(s, period);
    if (g == s->group_count) return BREEZE_ERROR_INVALID_ARGUMENT;
    const uint32_t start = s->groups[g].first_bucket, old = membership(s, slot);
    if (old >= start && old - start < period) {
        if (changed) *changed = false;
        return BREEZE_ERROR_NONE;
    }
    uint32_t best = start;
    for (uint32_t b = start + 1; b < start + period; ++b) {
        if (s->populations[b] < s->populations[best]) best = b;
    }
    move_slot(s, slot, best);
    if (changed) *changed = true;
    return BREEZE_ERROR_NONE;
}

breeze_error_t breeze_scheduler_set_period(breeze_scheduler_t* s, size_t slot, uint32_t period)
{
    return set_period(s, slot, period, NULL);
}

breeze_error_t breeze_scheduler_set_period_ex(
    breeze_scheduler_t* s, size_t slot, uint32_t period, bool* changed
)
{
    if (!changed) return BREEZE_ERROR_INVALID_ARGUMENT;
    return set_period(s, slot, period, changed);
}

static unsigned low_bit(uint64_t x)
{
    unsigned n = 0;
    if (!(x & UINT64_C(0xffffffff))) { x >>= 32; n += 32; }
    if (!(x & UINT64_C(0xffff))) { x >>= 16; n += 16; }
    if (!(x & UINT64_C(0xff))) { x >>= 8; n += 8; }
    if (!(x & UINT64_C(0xf))) { x >>= 4; n += 4; }
    if (!(x & UINT64_C(3))) { x >>= 2; n += 2; }
    return n + (unsigned)((x & 1) == 0);
}

/* Separate optional path: periodic-only collection retains its shortcuts. */
static size_t collect_wake(breeze_scheduler_t* s, size_t k, size_t total, size_t* due)
{
    size_t n = 0;
    uint64_t* requested = s->wake + s->words;
    for (size_t w = 0; w < s->words; ++w) {
        const uint64_t awake = s->wake[w];
        uint64_t bits = 0;
        if (awake) {
            if (total == s->count) bits = awake;
            else {
                for (size_t j = 0; j < k; ++j) bits |= s->active[j][w];
                bits &= awake;
            }
        }
        bits |= requested[w];
        requested[w] = 0;
        while (bits) {
            due[n++] = w * 64 + low_bit(bits);
            bits &= bits - 1;
        }
    }
    return n;
}

static size_t collect_dynamic(breeze_scheduler_t* s, uint64_t frame, size_t* due)
{
    if (!s->count) return 0;
    size_t k = 0, total = 0;
    for (size_t g = 0; g < s->group_count; ++g) {
        const uint32_t p = s->groups[g].period;
        /* Enumerate only phases with a deadline in the collected interval.
         * First collection includes frame zero; subsequent calls exclude last_frame.
         * Keep bucket order identical to the full scan, including wraparound. */
        uint32_t lo = 0, hi = p, tail = p;
        if (!s->started) {
            if (frame < p - 1u) hi = (uint32_t)frame + 1u;
        } else if (frame - s->last_frame < p) {
            const uint32_t span = (uint32_t)(frame - s->last_frame);
            hi = (uint32_t)(frame % p) + 1u;
            if (span <= hi) lo = hi - span;
            else tail = p - (span - hi);
        }
        for (uint32_t q = lo; q < p;) {
            if (q == hi) q = tail;
            if (q == p) break;
            const uint32_t b = s->groups[g].first_bucket + q++;
            if (!s->populations[b]) continue;
            s->active[k++] = s->bits + (size_t)b * s->words;
            total += s->populations[b];
        }
    }
    if (s->wake) return collect_wake(s, k, total, due);
    size_t n = 0;
    if (total == s->count) {
        for (; n < total; ++n) due[n] = n;
    } else if (k) {
        for (size_t w = 0; w < s->words; ++w) {
            uint64_t bits = s->active[0][w];
            for (size_t j = 1; j < k; ++j) bits |= s->active[j][w];
            while (bits) {
                due[n++] = w * 64 + low_bit(bits);
                bits &= bits - 1;
            }
        }
    }
    return n;
}

breeze_error_t breeze_scheduler_collect(
    breeze_scheduler_t* s, uint64_t frame, size_t* due,
    size_t capacity, size_t* written, breeze_schedule_order_t order
)
{
    if (!s || !written || capacity < s->count || (s->count && !due) ||
        (s->started && frame <= s->last_frame) ||
        (order != BREEZE_SCHEDULE_ORDERED && order != BREEZE_SCHEDULE_DIRECT) ||
        (s->dynamic && order == BREEZE_SCHEDULE_DIRECT)) return BREEZE_ERROR_INVALID_ARGUMENT;
    *written = s->dynamic ? collect_dynamic(s, frame, due) : collect_static(s, frame, due, order);
    s->last_frame = frame;
    s->started = true;
    return BREEZE_ERROR_NONE;
}
