// SPDX-License-Identifier: MIT
#include "bt11p6_wake.h"
#include <stdlib.h>

void bt6_destroy(bt6_wake_t* s)
{
    if (!s) return;
    bt54_destroy(&s->periodic);
    free(s->awake);
    free(s->requested);
    *s = (bt6_wake_t){0};
}

bool bt6_init(bt6_wake_t* s, const bt51_slot_t* slots, size_t count)
{
    if (!s) return false;
    bt6_wake_t t = {0};
    if (!bt54_init(&t.periodic, slots, count)) return false;
    if (count) {
        t.awake = calloc(t.periodic.words, sizeof(uint64_t));
        t.requested = calloc(t.periodic.words, sizeof(uint64_t));
        if (!t.awake || !t.requested) { bt6_destroy(&t); return false; }
        for (size_t i = 0; i < count; ++i)
            t.awake[i / 64] |= UINT64_C(1) << (i % 64);
    }
    *s = t;
    return true;
}

static bool valid(const bt6_wake_t* s, size_t i)
{
    return s && i < s->periodic.count &&
        (!s->periodic.started || s->periodic.last_frame != UINT64_MAX);
}

bool bt6_set_awake(bt6_wake_t* s, size_t agent, bool awake)
{
    if (!valid(s, agent)) return false;
    const uint64_t mask = UINT64_C(1) << (agent % 64);
    if (awake) s->awake[agent / 64] |= mask;
    else s->awake[agent / 64] &= ~mask;
    return true;
}

bool bt6_request(bt6_wake_t* s, size_t agent)
{
    if (!valid(s, agent)) return false;
    s->requested[agent / 64] |= UINT64_C(1) << (agent % 64);
    return true;
}

bool bt6_set(bt6_wake_t* s, size_t agent, bt51_slot_t slot)
{
    return s && bt54_set(&s->periodic, agent, slot);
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

bool bt6_collect(bt6_wake_t* s, uint64_t frame, size_t* due, size_t capacity, size_t* written)
{
    if (!s || !written) return false;
    bt54_dynamic_t* p = &s->periodic;
    if (capacity < p->count || (p->count && !due) ||
        (p->started && frame <= p->last_frame)) return false;
    static const uint32_t periods[] = {1, 2, 6, 30};
    const uint64_t* active[39];
    size_t k = 0, b = 0;
    for (size_t g = 0; g < 4; ++g) {
        const uint32_t period = periods[g];
        for (uint32_t q = 0; q < period; ++q, ++b) {
            if (!p->populations[b] || frame < q) continue;
            const uint64_t latest = frame - (frame - q) % period;
            if (p->started && latest <= p->last_frame) continue;
            active[k++] = p->bits + b * p->words;
        }
    }
    size_t n = 0;
    for (size_t w = 0; w < p->words; ++w) {
        uint64_t bits = 0;
        if (s->awake[w]) {
            for (size_t j = 0; j < k; ++j) bits |= active[j][w];
        }
        bits = (bits & s->awake[w]) | s->requested[w];
        s->requested[w] = 0;
        while (bits) {
            due[n++] = w * 64 + low_bit(bits);
            bits &= bits - 1;
        }
    }
    p->started = true;
    p->last_frame = frame;
    *written = n;
    return true;
}
