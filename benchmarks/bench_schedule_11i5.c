// SPDX-License-Identifier: MIT
#include "breeze.h"
#include "bt11p5_2_schedule.h"
#include "bt11p5_3_phase.h"
#include "bt11p5_4_dynamic.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%d: %s\n", __LINE__, #x); exit(1); } } while (0)
#define OK(x) CHECK((x) == BREEZE_ERROR_NONE)
static uint64_t now(void)
{
    struct timespec t;
    CHECK(!clock_gettime(CLOCK_MONOTONIC, &t));
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}
static uint32_t rng = 42;
static uint32_t next(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}
typedef struct { size_t agent; bt51_slot_t slot; } request_t;
typedef struct { size_t live, calls; } memory_t;
static void* allocate(void* context, size_t size)
{
    memory_t* m = context;
    void* p = malloc(size);
    if (p) { m->live += size; ++m->calls; }
    return p;
}
static void deallocate(void* context, void* pointer, size_t size)
{
    memory_t* m = context;
    CHECK(m->live >= size);
    m->live -= size;
    free(pointer);
}
static void* resize(void* context, void* pointer, size_t old_size, size_t size)
{
    (void)context; (void)pointer; (void)old_size; (void)size;
    CHECK(false);
    return NULL;
}

int main(int argc, char** argv)
{
    CHECK(argc == 8);
    const size_t n = strtoul(argv[1], NULL, 10), requests = strtoul(argv[2], NULL, 10);
    const size_t frames = strtoul(argv[3], NULL, 10), warmup = strtoul(argv[4], NULL, 10);
    const bool dynamic = !strcmp(argv[5], "dynamic"), direct = !strcmp(argv[5], "direct");
    const bool production = !strcmp(argv[6], "production"), gaps = !strcmp(argv[7], "gaps");
    CHECK(dynamic || direct || !strcmp(argv[5], "ordered"));
    CHECK(production || !strcmp(argv[6], "research"));
    CHECK(gaps || !strcmp(argv[7], "consecutive"));
    CHECK(n && n <= 1000000 && requests <= n && frames && frames <= 10000 && warmup <= 10000);
    CHECK(dynamic || !requests);
    const uint32_t periods[] = {1, 2, 6, 30};
    bt51_slot_t* slots = malloc(n * sizeof(*slots));
    breeze_schedule_slot_t* prod_slots = malloc(n * sizeof(*prod_slots));
    size_t* due = malloc(n * sizeof(*due));
    request_t* req = malloc((requests ? requests : 1) * sizeof(*req));
    CHECK(slots && prod_slots && due && req);
    CHECK(bt53_assign(slots, n, "mixed", "balanced_ordinal", 42));
    for (size_t i = 0; i < n; ++i) prod_slots[i] = (breeze_schedule_slot_t){slots[i].period, 0};
    OK(breeze_schedule_balance(prod_slots, n, NULL));
    for (size_t i = 0; i < n; ++i) CHECK(prod_slots[i].period == slots[i].period && prod_slots[i].phase == slots[i].phase);
    bt54_dynamic_t dyn = {0};
    bt52_schedule_t grouped = {0};
    breeze_scheduler_t* scheduler = NULL;
    memory_t mem = {0};
    const breeze_allocator_t allocator = {&mem, allocate, resize, deallocate};
    uint64_t start = now();
    if (production) {
        if (dynamic) OK(breeze_scheduler_create_dynamic(prod_slots,n,periods,4,&allocator,&scheduler));
        else OK(breeze_scheduler_create_static(prod_slots,n,&allocator,&scheduler));
    } else if (dynamic) CHECK(bt54_init(&dyn,slots,n));
    else CHECK(bt52_init(&grouped,slots,n));
    const uint64_t construction = now() - start;
    const size_t bytes = production ? mem.live : dynamic ? sizeof dyn + 39*dyn.words*sizeof(uint64_t)+n
        : sizeof grouped + n*sizeof(*grouped.indices)+grouped.group_count*sizeof(*grouped.groups)
          +grouped.bucket_count*(sizeof(*grouped.buckets)+sizeof(*grouped.heap));
    const size_t calls = mem.calls;
    printf("%" PRIu64 ",%zu,%zu\n",construction,bytes,n*sizeof(*due));
    uint64_t frame = 0;
    for (size_t step = 0; step < frames+warmup; ++step) {
        if (step) frame += gaps && step % 11 == 0 ? 7 : 1;
        for (size_t j = 0; j < requests; ++j) {
            size_t i = next()%n;
            uint32_t p = periods[next()%4];
            req[j] = (request_t){i,{p,next()%p}};
        }
        start = now();
        for (size_t j = 0; j < requests; ++j) {
            if (production) OK(breeze_scheduler_set(scheduler,req[j].agent,(breeze_schedule_slot_t){req[j].slot.period,req[j].slot.phase}));
            else CHECK(bt54_set(&dyn,req[j].agent,req[j].slot));
        }
        uint64_t migration = now()-start;
        size_t written = 0;
        start = now();
        if (production) OK(breeze_scheduler_collect(scheduler,frame,due,n,&written,direct ? BREEZE_SCHEDULE_DIRECT : BREEZE_SCHEDULE_ORDERED));
        else if (dynamic) CHECK(bt54_collect(&dyn,frame,due,n,&written));
        else CHECK(bt52_collect(&grouped,frame,due,n,&written,direct ? BT52_DIRECT : BT52_ORDERED_SMALL));
        const uint64_t collection = now()-start;
        uint64_t hash = UINT64_C(14695981039346656037);
        for (size_t i = 0; i < written; ++i) {
            CHECK(due[i] < n && (direct || !i || due[i] > due[i-1]));
            hash = (hash^due[i])*UINT64_C(1099511628211);
        }
        CHECK(mem.calls == calls);
        printf("%zu,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%zu,%" PRIu64 "\n",step,frame,migration,collection,written,hash);
    }
    breeze_scheduler_destroy(scheduler);
    CHECK(!mem.live);
    bt54_destroy(&dyn);
    bt52_destroy(&grouped);
    free(req); free(due); free(prod_slots); free(slots);
}
