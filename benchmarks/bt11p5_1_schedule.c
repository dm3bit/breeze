// SPDX-License-Identifier: MIT
#include "bt11p5_1_schedule.h"

bool bt51_init(bt51_schedule_t* s, const bt51_slot_t* slots, size_t count)
{
    if (!s || (count && !slots)) return false;
    for (size_t i = 0; i < count; ++i) {
        if (!slots[i].period || slots[i].phase >= slots[i].period) return false;
    }
    *s = (bt51_schedule_t){.slots = slots, .count = count};
    return true;
}

bool bt51_collect(bt51_schedule_t* s, uint64_t frame, size_t* due,
                  size_t capacity, size_t* written)
{
    if (!s || !written || capacity < s->count || (s->count && !due) ||
        (s->started && frame <= s->last_frame)) return false;
    size_t n = 0;
    for (size_t i = 0; i < s->count; ++i) {
        const bt51_slot_t slot = s->slots[i];
        if (frame < slot.phase) continue;
        const uint64_t latest = frame - (frame - slot.phase) % slot.period;
        if (!s->started || latest > s->last_frame) due[n++] = i;
    }
    s->last_frame = frame;
    s->started = true;
    *written = n;
    return true;
}
