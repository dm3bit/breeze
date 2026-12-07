// SPDX-License-Identifier: MIT
#include "bt11p3c_model.h"
#include "bt11p6_wake.h"
#include "bt11p5_3_phase.h"
#include <inttypes.h>
#include <string.h>
#include <time.h>
#include <errno.h>

static uint64_t now_ns(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) abort();
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}
static size_t number(const char* s, size_t max)
{
    char* end;
    errno = 0;
    unsigned long long n = strtoull(s, &end, 10);
    if (errno || end == s || *end || !n || n > max) exit(EXIT_FAILURE);
    return (size_t)n;
}
static uint64_t mix(uint64_t h, uint64_t x)
{
    return (h ^ x) * UINT64_C(1099511628211);
}
/* Absolute simulation time. Input transitions sampled on due ticks only;
 * remembered is a latched synthetic event, detected across skipped ticks.
 * No replay of missed evaluations. */
static void sample(guard_t* g, uint64_t frame, size_t i)
{
    const uint64_t q = frame + i % 128u;
    const uint64_t old = (uint64_t)(g->time * 4.0);
    /* Accelerated synthetic time: 0.25 seconds per scheduler frame. */
    g->time = (double)q * .25;
    unsigned phase = (unsigned)(q % 128u);
    g->visible = phase >= 32u && phase < 80u;
    g->critical = phase >= 56u && phase < 64u;
    if (q >= 80u && (old < 80u || (q - 80u)/128u > (old - 80u)/128u)) {
        g->remembered = true;
        g->ticks[SEARCH] = 0;
    }
    g->blocked = phase < 4u;
    g->animation_done = phase % 4u == 0u;
}
static uint64_t checksum(const guard_t* guards, size_t count)
{
    uint64_t h = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < count; ++i) {
        const guard_t* g = &guards[i];
        h = mix(h, (uint64_t)(g->time*4.0));
        h = mix(h, g->critical); h = mix(h, g->visible); h = mix(h, g->remembered);
        h = mix(h, g->blocked); h = mix(h, g->animation_done);
        h = mix(h, g->chance_draws); h = mix(h, g->wait_draws); h = mix(h, g->lifecycle_error);
        for (size_t k = 0; k < ACTION_COUNT; ++k) {
            h = mix(h, g->enters[k]); h = mix(h, g->ticks[k]); h = mix(h, g->exits[k]);
            h = mix(h, g->aborts[k]); h = mix(h, g->active[k]);
        }
    }
    return h;
}
int main(int argc, char** argv)
{
    if(argc!=6) return 1;
    const size_t count=number(argv[1],1000000), frames=number(argv[2],10000), warmup=number(argv[3],10000);
    const size_t asleep=!strcmp(argv[4],"0")?0:number(argv[4],100);
    const bool production=!strcmp(argv[5],"production");
    if(!production && strcmp(argv[5],"research")) return 1;
    breeze_tree_t* tree=create_tree(false); if(!tree) abort();
    size_t align=breeze_instance_get_storage_alignment(tree), required=breeze_instance_get_storage_size(tree);
    if(!align || align>64 || 64%align || !required) abort();
    size_t stride=(required+align-1)/align*align;
    if(stride>(SIZE_MAX-63)/count) abort();
    unsigned char* backing=aligned_alloc(64,(count*stride+63)&~(size_t)63);
    guard_t* guards=calloc(count,sizeof(*guards)); bt51_slot_t* slots=calloc(count,sizeof(*slots));
    size_t* due=malloc(count*sizeof(*due));
    breeze_schedule_slot_t* prod_slots=malloc(count*sizeof(*prod_slots));
    if(!backing||!guards||!slots||!due||!prod_slots) abort();
    if(!bt53_assign(slots,count,"mixed","balanced_ordinal",42)) abort();
    bt6_wake_t wake={0};
    breeze_scheduler_t* scheduler=NULL;
    const uint32_t periods[]={1,2,6,30};
    if(production) {
        for(size_t i=0;i<count;++i) prod_slots[i]=(breeze_schedule_slot_t){slots[i].period,slots[i].phase};
        if(breeze_scheduler_create_dynamic(prod_slots,count,periods,4,NULL,&scheduler)!=BREEZE_ERROR_NONE ||
           breeze_scheduler_enable_wake(scheduler)!=BREEZE_ERROR_NONE) abort();
    } else if(!bt6_init(&wake,slots,count)) abort();
    for(size_t i=0;i<count;++i) {
        const bool awake=(i/20)%100>=asleep;
        if(production) {
            if(breeze_scheduler_set_awake(scheduler,i,awake)!=BREEZE_ERROR_NONE) abort();
        } else if(!bt6_set_awake(&wake,i,awake)) abort();
        guards[i].time=(double)(i%128u)*.25;
        guards[i].chance_sample=i%2?UINT32_MAX:0;
        guards[i].wait_sample=(uint32_t)i*UINT32_C(2654435761);
        if(!breeze_instance_init(tree,&guards[i],backing+i*stride,stride)) abort();
    }
    for(size_t f=0;f<frames+warmup;++f) {
        uint64_t start=now_ns();
        /* Deterministic sparse events: 0.1% of population requests per frame,
         * duplicates included. Both schedulers receive the same requests. */
        for(size_t j=0;j<count/1000;++j) {
            size_t i=(f*997+j*1031)%count;
            if(production) {
                if(breeze_scheduler_request(scheduler,i)!=BREEZE_ERROR_NONE ||
                   breeze_scheduler_request(scheduler,i)!=BREEZE_ERROR_NONE) abort();
            } else if(!bt6_request(&wake,i)||!bt6_request(&wake,i)) abort();
        }
        size_t n=0;
        if(production) {
            if(breeze_scheduler_collect(scheduler,f,due,count,&n,BREEZE_SCHEDULE_ORDERED)!=BREEZE_ERROR_NONE) abort();
        } else if(!bt6_collect(&wake,f,due,count,&n)) abort();
        uint64_t schedule=now_ns()-start, hash=0;
        for(size_t j=0;j<n;++j) {
            size_t i=due[j]; sample(&guards[i],f,i);
            breeze_status_t status;
            if(breeze_tick((breeze_instance_t*)(backing+i*stride),&status)!=BREEZE_ERROR_NONE || guards[i].lifecycle_error) abort();
            hash=mix(mix(hash,i),(uint64_t)status);
        }
        uint64_t elapsed=now_ns()-start;
        printf("%zu,%" PRIu64 ",%" PRIu64 ",%zu,%" PRIu64 "\n",f,schedule,elapsed,n,hash);
    }
    uint64_t before=checksum(guards,count);
    for(size_t i=0;i<count;++i) { breeze_instance_destroy((breeze_instance_t*)(backing+i*stride)); if(guards[i].lifecycle_error) abort(); for(size_t j=0;j<ACTION_COUNT;++j) if(guards[i].active[j]) abort(); }
    printf("%" PRIu64 ",%" PRIu64 "\n",before,checksum(guards,count));
    breeze_scheduler_destroy(scheduler); bt6_destroy(&wake); breeze_tree_destroy(tree);
    free(prod_slots); free(due); free(slots); free(guards); free(backing);
}
