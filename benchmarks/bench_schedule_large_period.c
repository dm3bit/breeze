// SPDX-License-Identifier: MIT
/* Raw collection latency, with identical fixtures for baseline and candidate. */
#include "breeze.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(EXIT_FAILURE); } } while (0)
#define OK(x) CHECK((x) == BREEZE_ERROR_NONE)

typedef struct {
    size_t bytes, calls;
} Memory;

static void* allocate(void* context, size_t size)
{
    Memory* m = context;
    void* p = malloc(size);
    if (p) { m->bytes += size; ++m->calls; }
    return p;
}

static void deallocate(void* context, void* pointer, size_t size)
{
    Memory* m = context;
    CHECK(m->bytes >= size);
    m->bytes -= size;
    free(pointer);
}

static void* resize(void* context, void* pointer, size_t old_size, size_t size)
{
    (void)context; (void)pointer; (void)old_size; (void)size;
    CHECK(false);
    return NULL;
}

static uint64_t now(void)
{
    struct timespec t;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &t) == 0);
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}

typedef struct {
    breeze_scheduler_t* scheduler;
    size_t first, count;
} Page;

typedef struct {
    uint64_t ns;
    size_t due;
} Sample;

static void run(size_t n, size_t page_size, uint32_t period, bool mixed,
                bool wake, uint32_t stride, size_t samples, size_t round)
{
    const size_t pages = (n + page_size - 1) / page_size;
    Page* page = calloc(pages, sizeof(*page));
    breeze_schedule_slot_t* slots = malloc(page_size * sizeof(*slots));
    size_t* due = malloc(n * sizeof(*due));
    Sample* raw = malloc(samples * sizeof(*raw));
    CHECK(page && slots && due && raw);
    uint32_t periods[8] = {1, 2, 6, 12, 30, 100};
    size_t groups = mixed ? 6 : 0;
    bool found = false;
    for (size_t i = 0; i < groups; ++i) found |= periods[i] == period;
    if (!found) periods[groups++] = period;
    Memory memory = {0};
    const breeze_allocator_t allocator = {&memory, allocate, resize, deallocate};
    for (size_t p = 0; p < pages; ++p) {
        page[p].first = p * page_size;
        page[p].count = n - page[p].first;
        if (page[p].count > page_size) page[p].count = page_size;
        for (size_t i = 0; i < page[p].count; ++i) {
            slots[i] = (breeze_schedule_slot_t){period, (uint32_t)((page[p].first + i) % period)};
        }
        OK(breeze_scheduler_create_dynamic(slots, page[p].count, periods, groups,
                                           &allocator, &page[p].scheduler));
        if (wake) OK(breeze_scheduler_enable_wake(page[p].scheduler));
        size_t ignored;
        OK(breeze_scheduler_collect(page[p].scheduler, 0, due, n, &ignored,
                                    BREEZE_SCHEDULE_ORDERED));
    }
    const size_t calls = memory.calls;
    uint64_t frame = 0;
    for (size_t step = 0; step < samples + 32; ++step) {
        uint64_t last = frame;
        frame += stride;
        size_t count = 0;
        const uint64_t start = now();
        for (size_t p = 0; p < pages; ++p) {
            size_t written = 0;
            OK(breeze_scheduler_collect(page[p].scheduler, frame, due + count,
                                       n - count, &written, BREEZE_SCHEDULE_ORDERED));
            for (size_t i = 0; i < written; ++i) due[count + i] += page[p].first;
            count += written;
        }
        const uint64_t elapsed = now() - start;
        /* Independent oracle: enumerate the expected ascending slot sequence.
         * No full population scan between sparse measurements. */
        size_t expected = 0;
        const uint64_t span = frame - last;
        const uint32_t width = span >= period ? period : (uint32_t)span;
        const uint32_t first = span >= period ? 0 : (uint32_t)((last + 1) % period);
        const uint64_t stop = (uint64_t)first + width;
        for (size_t base = 0; base < n; base += period) {
            if (stop > period) {
                for (uint32_t phase = 0; phase < stop - period && base + phase < n; ++phase) {
                    CHECK(expected < count && due[expected++] == base + phase);
                }
            }
            for (uint32_t phase = first; phase < period && phase < stop && base + phase < n; ++phase) {
                CHECK(expected < count && due[expected++] == base + phase);
            }
        }
        CHECK(expected == count && memory.calls == calls);
        if (step >= 32) raw[step - 32] = (Sample){elapsed, count};
    }
    for (size_t i = 0; i < samples; ++i) {
        printf("%zu,%zu,%zu,%u,%s,%d,%u,%zu,%zu,%zu,%" PRIu64 "\n",
               round, n, page_size, period, mixed ? "mixed" : "single", wake,
               stride, memory.bytes, i, raw[i].due, raw[i].ns);
    }
    for (size_t p = 0; p < pages; ++p) breeze_scheduler_destroy(page[p].scheduler);
    CHECK(memory.bytes == 0);
    free(raw); free(due); free(slots); free(page);
}

int main(int argc, char** argv)
{
    CHECK(argc == 3);
    const size_t samples = strtoul(argv[1], NULL, 10);
    const size_t rounds = strtoul(argv[2], NULL, 10);
    CHECK(samples && samples <= 10000 && rounds && rounds <= 100);
    const uint32_t periods[] = {1, 10, 30, 60, 100, 300, 1000, 3000};
    const size_t n = 100000;
    puts("round,resident,page_size,period,config,wake,stride,scheduler_bytes,sample,due,collect_ns");
    for (size_t r = 0; r < rounds; ++r) {
        /* 32 consecutive cases plus 8 gap/no-wake controls. */
        for (size_t j = 0; j < 40; ++j) {
            const size_t k = r % 2 ? 39 - j : j;
            if (k < 32) {
                run(n, k % 2 ? 4096 : n, periods[k / 4], (k / 2) % 2 != 0,
                    true, 1, samples, r);
            } else {
                const size_t c = k - 32;
                run(n, c % 2 ? 4096 : n, c / 4 ? 1000 : 100,
                    true, c / 2 % 2 != 0, 17, samples, r);
            }
        }
    }
    return EXIT_SUCCESS;
}
