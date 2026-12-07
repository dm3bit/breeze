// SPDX-License-Identifier: MIT
#define _GNU_SOURCE
#include "bt106_guard_model.h"
#include "bt11p2c.h"
#include "bt11p3b_storage.h"
#include <errno.h>
#include <inttypes.h>
#include <string.h>
#include <time.h>
#ifdef __linux__
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

typedef enum { CONTIG_INDEX, CONTIG_LINEAR, COMBINED_INDEX, COMBINED_LINEAR } mode_t_ceiling;
static const char* const names[] = {"contiguous_index", "contiguous_linear", "combined_index", "combined_linear"};
static size_t count;
static size_t* order;
static guard_t* guards;
static unsigned char* backing;
static size_t stride;
static size_t context_offset;
static bool combined;
static guard_t* guard_at(size_t i)
{
    return combined ? (guard_t*)(backing+i*stride+context_offset) : &guards[i];
}
static volatile uint64_t sink;
static uint64_t total;

static void update_guard(guard_t* g)
{
    g->time += .25;
    unsigned phase=(unsigned)((uint64_t)(g->time*4.0)%128u);
    g->visible=phase>=32u && phase<80u;
    g->critical=phase>=56u && phase<64u;
    if (phase==80u) { g->remembered=true; g->ticks[SEARCH]=0; }
    g->blocked=phase<4u;
    g->animation_done=(phase%4u)==0u;
}
/* Same per-visit input update, error/status checks and checksum for all
 * executors. Select the mode once per sweep, outside the inner loop. */
/* Keep the two indexed and two linear loops structurally matched. No
 * layout switch inside the measured visit; both use the same tick symbol. */
#define VISIT(g, instance) do { \
    guard_t* context=(g); \
    update_guard(context); \
    breeze_status_t status=BREEZE_FAILURE; \
    if (bt11p2d_tick((instance),&status)!=BREEZE_ERROR_NONE || context->lifecycle_error || \
        (status!=BREEZE_RUNNING && status!=BREEZE_SUCCESS)) abort(); \
    sum += status==BREEZE_SUCCESS; \
} while (0)
static void sweep(mode_t_ceiling mode)
{
    uint64_t sum=0;
    switch(mode) {
        case CONTIG_INDEX:
            for(size_t i=0;i<count;++i) {
                const size_t j=order[i];
                VISIT(&guards[j],(bt11p2d_instance_t*)(backing+j*stride));
            }
            break;
        case COMBINED_INDEX:
            for(size_t i=0;i<count;++i) {
                unsigned char* slot=backing+order[i]*stride;
                VISIT((guard_t*)(slot+context_offset),(bt11p2d_instance_t*)slot);
            }
            break;
        case CONTIG_LINEAR:
            for(size_t j=0,offset=0;j<count;++j,offset+=stride) {
                VISIT(&guards[j],(bt11p2d_instance_t*)(backing+offset));
            }
            break;
        case COMBINED_LINEAR:
            for(size_t j=0,offset=0;j<count;++j,offset+=stride) {
                unsigned char* slot=backing+offset;
                VISIT((guard_t*)(slot+context_offset),(bt11p2d_instance_t*)slot);
            }
            break;
    }
    total+=sum; sink=total;
}
#undef VISIT

/* Full application-state digest, outside timing. Fieldwise rather than raw
 * struct bytes (padding and pointers must not enter the checksum). */
static uint64_t mix(uint64_t hash,uint64_t value)
{
    return (hash^value)*UINT64_C(1099511628211);
}
static uint64_t application_checksum(void)
{
    uint64_t hash=UINT64_C(14695981039346656037);
    for(size_t i=0;i<count;++i) {
        const guard_t* g=guard_at(i);
        hash=mix(hash,(uint64_t)(g->time*4.0));
        hash=mix(hash,g->critical); hash=mix(hash,g->visible);
        hash=mix(hash,g->remembered); hash=mix(hash,g->blocked); hash=mix(hash,g->animation_done);
        hash=mix(hash,g->chance_sample); hash=mix(hash,g->wait_sample);
        hash=mix(hash,g->chance_draws); hash=mix(hash,g->wait_draws);
        hash=mix(hash,g->lifecycle_error);
        for(size_t k=0;k<ACTION_COUNT;++k) {
            hash=mix(hash,g->enters[k]); hash=mix(hash,g->ticks[k]);
            hash=mix(hash,g->exits[k]); hash=mix(hash,g->aborts[k]); hash=mix(hash,g->active[k]);
        }
    }
    return hash;
}
static uint64_t now_ns(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) abort();
    return (uint64_t)t.tv_sec*UINT64_C(1000000000)+(uint64_t)t.tv_nsec;
}
#ifdef __linux__
typedef struct { const char* name; uint32_t type; uint64_t config; int fd; } counter_t;
#define CACHE(c) ((uint64_t)(c) | ((uint64_t)PERF_COUNT_HW_CACHE_OP_READ<<8) | ((uint64_t)PERF_COUNT_HW_CACHE_RESULT_MISS<<16))
static counter_t counters[] = {
    {"cycles",PERF_TYPE_HARDWARE,PERF_COUNT_HW_CPU_CYCLES,-1},
    {"instructions",PERF_TYPE_HARDWARE,PERF_COUNT_HW_INSTRUCTIONS,-1},
    {"branches",PERF_TYPE_HARDWARE,PERF_COUNT_HW_BRANCH_INSTRUCTIONS,-1},
    {"branch_misses",PERF_TYPE_HARDWARE,PERF_COUNT_HW_BRANCH_MISSES,-1},
    {"cache_references",PERF_TYPE_HARDWARE,PERF_COUNT_HW_CACHE_REFERENCES,-1},
    {"cache_misses",PERF_TYPE_HARDWARE,PERF_COUNT_HW_CACHE_MISSES,-1},
    {"l1d_read_misses",PERF_TYPE_HW_CACHE,CACHE(PERF_COUNT_HW_CACHE_L1D),-1},
    {"llc_read_misses",PERF_TYPE_HW_CACHE,CACHE(PERF_COUNT_HW_CACHE_LL),-1},
    {"dtlb_read_misses",PERF_TYPE_HW_CACHE,CACHE(PERF_COUNT_HW_CACHE_DTLB),-1},
};
static void counters_start(void)
{
    for (size_t i=0;i<sizeof(counters)/sizeof(*counters);++i) {
        counter_t* c=&counters[i];
        struct perf_event_attr a={0};
        a.size=sizeof(a); a.type=c->type; a.config=c->config; a.disabled=1;
        a.exclude_kernel=1; a.exclude_hv=1;
        a.read_format=PERF_FORMAT_TOTAL_TIME_ENABLED|PERF_FORMAT_TOTAL_TIME_RUNNING;
        c->fd=(int)syscall(SYS_perf_event_open,&a,0,-1,-1,0);
        if (c->fd<0) fprintf(stderr,"counter %s unavailable: %s\n",c->name,strerror(errno));
    }
    for (size_t i=0;i<sizeof(counters)/sizeof(*counters);++i) if (counters[i].fd>=0) {
        if (ioctl(counters[i].fd,PERF_EVENT_IOC_ENABLE,0)<0) { close(counters[i].fd); counters[i].fd=-1; }
    }
}
static void counters_stop(uint64_t visits)
{
    for (size_t i=0;i<sizeof(counters)/sizeof(*counters);++i) if (counters[i].fd>=0) ioctl(counters[i].fd,PERF_EVENT_IOC_DISABLE,0);
    for (size_t i=0;i<sizeof(counters)/sizeof(*counters);++i) {
        counter_t* c=&counters[i]; uint64_t v[3];
        if (c->fd>=0) {
            if (read(c->fd,v,sizeof(v))==(ssize_t)sizeof(v) && v[1] && v[2])
                printf("counter,%s,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%.9f\n",c->name,v[0],v[1],v[2],(double)v[0]*(double)v[1]/(double)v[2]/(double)visits);
            close(c->fd);
        }
    }
}
#endif
static size_t number(const char* s, size_t max)
{
    char* end; errno=0; unsigned long long v=strtoull(s,&end,10);
    if (errno || end==s || *end || !v || v>max) exit(EXIT_FAILURE);
    return (size_t)v;
}
int main(int argc,char** argv)
{
    if(argc!=6) {fprintf(stderr,"usage: %s contiguous_index|contiguous_linear|combined_index|combined_linear count sequential|shuffled sweeps timing|counters\n",argv[0]); return 1;}
    size_t m=0;
    while(m<sizeof(names)/sizeof(*names) && strcmp(names[m],argv[1])) ++m;
    if(m==sizeof(names)/sizeof(*names)) return 1;
    const mode_t_ceiling mode=(mode_t_ceiling)m;
    count=number(argv[2],1000000);
    const size_t sweeps=number(argv[4],10000000);
    const bool shuffled=!strcmp(argv[3],"shuffled"), profile=!strcmp(argv[5],"counters");
    if((!shuffled && strcmp(argv[3],"sequential")) || (!profile && strcmp(argv[5],"timing"))) return 1;
    const bool linear=mode==CONTIG_LINEAR || mode==COMBINED_LINEAR;
    combined=mode==COMBINED_INDEX || mode==COMBINED_LINEAR;
    if(linear && shuffled) return 1;
    if(!linear) { order=malloc(count*sizeof(*order)); if(!order) return 1; }
    if(!combined) { guards=calloc(count,sizeof(*guards)); if(!guards) return 1; }
    breeze_tree_t* tree=bt11p2b_create_tree();
    if(!tree || !bt11p2c_compatible(tree)) abort();
    stride=combined ? bt11p3b_slot_size() : bt11p2d_instance_size();
    context_offset=combined ? bt11p3b_context_offset() : 0;
    const size_t alignment=combined ? bt11p3b_slot_alignment() : bt11p3a_alignment();
    if(!stride || stride%alignment || count>SIZE_MAX/stride) abort();
    backing=malloc(count*stride);
    if(!backing) return 1;
    for(size_t i=0;i<count;++i) {
        if(order) order[i]=i;
        unsigned char* slot=backing+i*stride;
        bt11p2d_instance_t* instance=combined ? bt11p3b_init(tree,slot,stride) :
            bt11p3a_init(tree,&guards[i],slot,stride);
        if(!instance) abort();
        guard_t* g=guard_at(i);
        g->time=(double)(i%128u)*.25;
        g->chance_sample=(i%2u)?UINT32_MAX:0;
        g->wait_sample=(uint32_t)i*UINT32_C(2654435761);
    }
    if(shuffled) {
        uint32_t seed=UINT32_C(0x9e3779b9);
        for(size_t i=count;i>1;--i) {
            seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
            const size_t j=(size_t)seed%i,tmp=order[i-1]; order[i-1]=order[j]; order[j]=tmp;
        }
    }
    const size_t warmup=256u;
    for(size_t i=0;i<warmup;++i) sweep(mode);
    for(size_t i=0;i<count;++i) if(!guard_at(i)->wait_draws || !guard_at(i)->ticks[NORMAL] || !guard_at(i)->ticks[RETREAT]) abort();
    total=0;
#ifdef __linux__
    if(profile) counters_start();
#else
    if(profile) fprintf(stderr,"hardware counters unavailable on this platform\n");
#endif
    const uint64_t start=now_ns();
    for(size_t i=0;i<sweeps;++i) sweep(mode);
    const uint64_t elapsed=now_ns()-start, visits=(uint64_t)count*(uint64_t)sweeps;
#ifdef __linux__
    if(profile) counters_stop(visits);
#endif
    const uint64_t checksum=application_checksum();
    const size_t state_bytes=bt11p2d_state_size();
    const size_t instance_bytes=bt11p2d_instance_size();
    for(size_t i=0;i<count;++i) {
        if(bt11p3a_fini((bt11p2d_instance_t*)(backing+i*stride))!=BREEZE_ERROR_NONE) abort();
        if(guard_at(i)->lifecycle_error) abort();
        for(size_t k=0;k<ACTION_COUNT;++k) if(guard_at(i)->active[k]) abort();
    }
    const uint64_t destruction_checksum=application_checksum();
    printf("result,%s,%zu,%s,%zu,%zu,%" PRIu64 ",%.9f,%" PRIu64 ",%zu,%zu,%zu,%zu,%" PRIu64 ",%" PRIu64 "\n",
        argv[1],count,argv[3],sweeps,warmup,elapsed,(double)elapsed/(double)visits,total,
        breeze_tree_get_node_count(tree),state_bytes,sizeof(*guards),instance_bytes,checksum,destruction_checksum);
    printf("storage,%zu,%zu,%zu,%zu,%zu\n",stride,count*stride,combined ? 0 : count*sizeof(*guards),order ? count*sizeof(*order) : 0,context_offset);
    breeze_tree_destroy(tree);
    free(backing); free(guards); free(order);
    return 0;
}
