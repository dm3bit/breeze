// SPDX-License-Identifier: MIT
#include "bt11p3c_model.h"
#include "bt11p2c.h"
#include "bt11p3a_storage.h"
#include "bt11p4_4_pool.h"
#include <math.h>
#include <sched.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"check failed line %d: %s\n",__LINE__,#x); abort(); } } while (0)
typedef struct {
    guard_t a,b;
    breeze_instance_t* generic;
    bt11p2d_instance_t* compact;
    breeze_status_t status;
    breeze_error_t error;
} pair_t;
static void compare_guard(const guard_t* a,const guard_t* b)
{
    CHECK((a->time==b->time || (isnan(a->time) && isnan(b->time))) &&
        a->critical==b->critical && a->visible==b->visible && a->remembered==b->remembered &&
        a->blocked==b->blocked && a->animation_done==b->animation_done &&
        a->chance_sample==b->chance_sample && a->wait_sample==b->wait_sample &&
        a->chance_draws==b->chance_draws && a->wait_draws==b->wait_draws);
    CHECK(!a->lifecycle_error && !b->lifecycle_error);
    for(size_t k=0;k<ACTION_COUNT;++k) {
        CHECK(a->enters[k]==b->enters[k] && a->ticks[k]==b->ticks[k] &&
            a->exits[k]==b->exits[k] && a->aborts[k]==b->aborts[k] && a->active[k]==b->active[k]);
    }
}
static void inputs(guard_t* g,unsigned i,unsigned seed)
{
    unsigned phase=(i+seed)%128u;
    g->time=(double)i*.25;
    g->visible=phase>=32 && phase<80;
    g->critical=phase>=56 && phase<64;
    if(phase==80) {g->remembered=true;g->ticks[SEARCH]=0;}
    g->blocked=phase<4; g->animation_done=phase%4==0;
    g->chance_sample=(seed%2)?UINT32_MAX:0; g->wait_sample=seed*UINT32_C(2654435761);
    if(i%137==100) g->time=NAN;
    if(i%137==101) g->time=-1;
    if(i%137==102) g->time=0;
}
static uint64_t tick_range(void* context, size_t begin, size_t end)
{
    pair_t* pairs = context;
    for (size_t i = begin; i < end; ++i) {
        pair_t* p = &pairs[i];
        p->status = BREEZE_FAILURE;
#ifdef BT46_GENERIC
        p->error = breeze_tick(p->generic, &p->status);
#else
        p->error = bt11p2d_tick(p->compact, &p->status);
#endif
    }
    return end - begin;
}
int main(void)
{
    cpu_set_t allowed;
    CHECK(!sched_getaffinity(0, sizeof(allowed), &allowed));
    int cpus[4]; size_t workers = 0;
    for (int i = 0; i < CPU_SETSIZE && workers < 4; ++i)
        if (CPU_ISSET((size_t)i, &allowed)) cpus[workers++] = i;
    CHECK(workers);
    cpu_set_t coordinator;
    CPU_ZERO(&coordinator); CPU_SET((size_t)cpus[0], &coordinator);
    CHECK(!sched_setaffinity(0, sizeof(coordinator), &coordinator));
    const size_t count = 257;
    pair_t* pairs = calloc(count, sizeof(*pairs));
    CHECK(pairs);
    breeze_tree_t* tree = bt11p2b_create_tree();
    CHECK(tree && bt11p2c_compatible(tree));
    size_t stride = bt11p2d_instance_size();
    unsigned char* storage = malloc(count * stride);
    CHECK(storage);
    const size_t generic_size = breeze_instance_get_storage_size(tree);
    const size_t generic_align = breeze_instance_get_storage_alignment(tree);
    CHECK(generic_size && generic_align && generic_align <= 64 && 64 % generic_align == 0);
    const size_t generic_stride = (generic_size + generic_align - 1) / generic_align * generic_align;
    unsigned char* generic_storage = aligned_alloc(64, (count * generic_stride + 63u) & ~(size_t)63u);
    CHECK(generic_storage);
    for (size_t i = 0; i < count; ++i) {
        pairs[i].generic = breeze_instance_init(tree, &pairs[i].a, generic_storage+i*generic_stride, generic_stride);
        pairs[i].compact = bt11p3a_init(tree, &pairs[i].b, storage+i*stride, stride);
        CHECK(pairs[i].generic && pairs[i].compact);
    }
    bt44_pool_t* pool = bt44_pool_create(count, workers, cpus, tick_range, pairs,
        NULL, 128, false, true);
    CHECK(pool);
    for (unsigned tick = 0; tick < 1024; ++tick) {
        for (size_t i = 0; i < count; ++i) {
            inputs(&pairs[i].a,tick,(unsigned)i);
            inputs(&pairs[i].b,tick,(unsigned)i);
        }
        CHECK(bt44_pool_dispatch(pool)==count);
        for (size_t i = 0; i < count; ++i) {
            pair_t* p = &pairs[i];
            breeze_status_t status = BREEZE_FAILURE;
#ifdef BT46_GENERIC
            CHECK(bt11p2d_tick(p->compact,&status)==p->error);
#else
            CHECK(breeze_tick(p->generic,&status)==p->error);
#endif
            CHECK(status==p->status);
            compare_guard(&p->a,&p->b);
            CHECK(bt11p2d_matches(p->compact,p->generic));
            if (tick%89==0) {
                CHECK(breeze_instance_abort(p->generic)==bt11p2d_abort(p->compact));
                compare_guard(&p->a,&p->b);
                CHECK(bt11p2d_matches(p->compact,p->generic));
            }
        }
    }
    bt44_pool_destroy(pool);
    for (size_t i = 0; i < count; ++i) {
        breeze_instance_destroy(pairs[i].generic);
        CHECK(bt11p3a_fini(pairs[i].compact)==BREEZE_ERROR_NONE);
        compare_guard(&pairs[i].a,&pairs[i].b);
    }
    free(generic_storage);
    free(storage); free(pairs); breeze_tree_destroy(tree);
    printf("%zu workers, %zu per-agent generic/parallel state comparisons: PASS\n",workers,count*1024);
}
