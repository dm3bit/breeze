// SPDX-License-Identifier: MIT
#include "bt11p5_4_dynamic.h"
#include <stdlib.h>

static const uint32_t periods[] = {1, 2, 6, 30};
static const unsigned offsets[] = {0, 1, 3, 9};

static unsigned group(uint32_t period)
{
    for (unsigned g = 0; g < 4; ++g)
        if (periods[g] == period) return g;
    return 4;
}

static unsigned bucket(bt51_slot_t slot)
{
    const unsigned g = group(slot.period);
    return g == 4 || slot.phase >= slot.period ? 39 : offsets[g] + slot.phase;
}

static void insert(bt54_dynamic_t* s, size_t i, unsigned b)
{
    s->bits[b * s->words + i / 64] |= UINT64_C(1) << (i % 64);
    s->membership[i] = (uint8_t)b;
    ++s->populations[b];
}

void bt54_destroy(bt54_dynamic_t* s)
{
    if (!s) return;
    free(s->bits);
    free(s->membership);
    *s = (bt54_dynamic_t){0};
}

bool bt54_init(bt54_dynamic_t* s, const bt51_slot_t* slots, size_t count)
{
    if (!s || (count && !slots) || count > UINT32_MAX) return false;
    bt54_dynamic_t t = {.count = count, .words = count / 64 + (count % 64 != 0)};
    if (t.words > (size_t)PTRDIFF_MAX / sizeof(uint64_t) / 39) return false;
    if (count) {
        t.bits = calloc(t.words * 39, sizeof(*t.bits));
        t.membership = malloc(count);
        if (!t.bits || !t.membership) goto fail;
    }
    for (size_t i = 0; i < count; ++i) {
        const unsigned b = bucket(slots[i]);
        if (b == 39) goto fail;
        insert(&t, i, b);
    }
    *s = t;
    return true;
fail:
    bt54_destroy(&t);
    return false;
}

bool bt54_set(bt54_dynamic_t* s, size_t agent, bt51_slot_t slot)
{
    const unsigned b = bucket(slot);
    if (!s || agent >= s->count || b == 39 ||
        (s->started && s->last_frame == UINT64_MAX)) return false;
    const unsigned old = s->membership[agent];
    if (old == b) return true;
    s->bits[old * s->words + agent / 64] &= ~(UINT64_C(1) << (agent % 64));
    --s->populations[old];
    insert(s, agent, b);
    return true;
}

bool bt54_set_period(bt54_dynamic_t* s, size_t agent, uint32_t period)
{
    const unsigned g = group(period);
    if (!s || agent >= s->count || g == 4 ||
        (s->started && s->last_frame == UINT64_MAX)) return false;
    const unsigned start = offsets[g], old = s->membership[agent];
    if (old >= start && old - start < period) return true;
    unsigned best = start;
    for (unsigned b = start + 1; b < start + period; ++b)
        if (s->populations[b] < s->populations[best]) best = b;
    return bt54_set(s, agent, (bt51_slot_t){period, best - start});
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

bool bt54_collect(bt54_dynamic_t* s, uint64_t frame, size_t* due,
                  size_t capacity, size_t* written)
{
    if (!s || !written || capacity < s->count || (s->count && !due) ||
        (s->started && frame <= s->last_frame)) return false;
    const uint64_t* active[39];
    size_t k = 0, total = 0;
    for (unsigned g = 0; g < 4; ++g) {
        const uint32_t p = periods[g];
        for (uint32_t q = 0; q < p; ++q) {
            const unsigned b = offsets[g] + q;
            if (!s->populations[b] || frame < q) continue;
            const uint64_t latest = frame - (frame - q) % p;
            if (s->started && latest <= s->last_frame) continue;
            active[k++] = s->bits + b * s->words;
            total += s->populations[b];
        }
    }
    size_t n = 0;
    if (total == s->count) {
        for (; n < total; ++n) due[n] = n;
    } else if (k) {
        for (size_t w = 0; w < s->words; ++w) {
            uint64_t bits = active[0][w];
            for (size_t j = 1; j < k; ++j) bits |= active[j][w];
            while (bits) {
                due[n++] = w * 64 + low_bit(bits);
                bits &= bits - 1;
            }
        }
    }
    s->started = true;
    s->last_frame = frame;
    *written = n;
    return true;
}
