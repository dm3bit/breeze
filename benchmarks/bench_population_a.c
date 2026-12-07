// SPDX-License-Identifier: MIT
#define _GNU_SOURCE
#include "bt106_guard_model.h"
#include "bt11p2c.h"
#include "bt11p3a_storage.h"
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

typedef enum { COMPACT, CONTIG_PTR, CONTIG_INDEX, CONTIG_LINEAR } mode_t_ceiling;
static const char* const names[] = {"compact", "contiguous_ptr", "contiguous_index", "contiguous_linear"};
static size_t count;
static size_t* order;
static guard_t* guards;
static unsigned char* backing;
static size_t stride;
static bt11p2d_instance_t** compact_instances;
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
#define LOOP(tick_expression) \
    for (size_t i=0; i<count; ++i) { \
        const size_t j=order[i]; \
        update_guard(&guards[j]); \
        breeze_status_t status=BREEZE_FAILURE; \
        if ((tick_expression)!=BREEZE_ERROR_NONE || guards[j].lifecycle_error || \
            (status!=BREEZE_RUNNING && status!=BREEZE_SUCCESS)) abort(); \
        sum += status==BREEZE_SUCCESS; \
    }
static void sweep(mode_t_ceiling mode)
{
    uint64_t sum=0;
    switch(mode) {
        case COMPACT:
        case CONTIG_PTR: LOOP(bt11p2d_tick(compact_instances[j],&status)); break;
        case CONTIG_INDEX: LOOP(bt11p2d_tick((bt11p2d_instance_t*)(backing+j*stride),&status)); break;
        case CONTIG_LINEAR:
            for (size_t j=0, offset=0;j<count;++j,offset+=stride) {
                update_guard(&guards[j]);
                breeze_status_t status=BREEZE_FAILURE;
                if (bt11p2d_tick((bt11p2d_instance_t*)(backing+offset),&status)!=BREEZE_ERROR_NONE ||
                    guards[j].lifecycle_error || (status!=BREEZE_RUNNING && status!=BREEZE_SUCCESS)) abort();
                sum += status==BREEZE_SUCCESS;
            }
            break;
    }
    total+=sum; sink=total;
}
#undef LOOP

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
        const guard_t* g=&guards[i];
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
    if(argc!=6) {fprintf(stderr,"usage: %s compact|contiguous_ptr|contiguous_index|contiguous_linear count sequential|shuffled sweeps timing|counters\n",argv[0]); return 1;}
    size_t m=0;
    while(m<sizeof(names)/sizeof(*names) && strcmp(names[m],argv[1])) ++m;
    if(m==sizeof(names)/sizeof(*names)) return 1;
    const mode_t_ceiling mode=(mode_t_ceiling)m;
    count=number(argv[2],1000000);
    const size_t sweeps=number(argv[4],10000000);
    const bool shuffled=!strcmp(argv[3],"shuffled"), profile=!strcmp(argv[5],"counters");
    if((!shuffled && strcmp(argv[3],"sequential")) || (!profile && strcmp(argv[5],"timing"))) return 1;
    if(mode==CONTIG_LINEAR && shuffled) return 1;
    if(mode!=CONTIG_LINEAR) order=malloc(count*sizeof(*order));
    guards=calloc(count,sizeof(*guards));
    if((mode!=CONTIG_LINEAR && !order) || !guards) return 1;
    for(size_t i=0;i<count;++i) {
        if(order) order[i]=i;
        guards[i].time=(double)(i%128u)*.25;
        guards[i].chance_sample=(i%2u)?UINT32_MAX:0;
        guards[i].wait_sample=(uint32_t)i*UINT32_C(2654435761);
    }
    if(shuffled) {
        uint32_t seed=UINT32_C(0x9e3779b9);
        for(size_t i=count;i>1;--i) {
            seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
            const size_t j=(size_t)seed%i,tmp=order[i-1]; order[i-1]=order[j]; order[j]=tmp;
        }
    }
    breeze_tree_t* tree=bt11p2b_create_tree();
    if(!tree || !bt11p2c_compatible(tree)) abort();
    stride=bt11p2d_instance_size();
    if (!stride || stride%bt11p3a_alignment() || count>SIZE_MAX/stride) abort();
    if(mode==COMPACT || mode==CONTIG_PTR) {
        compact_instances=calloc(count,sizeof(*compact_instances));
        if(!compact_instances) return 1;
    }
    if(mode!=COMPACT) {
        backing=malloc(count*stride);
        if(!backing) return 1;
    }
    for(size_t i=0;i<count;++i) {
        bt11p2d_instance_t* instance=mode==COMPACT ? bt11p2d_create(tree,&guards[i]) :
            bt11p3a_init(tree,&guards[i],backing+i*stride,stride);
        if(!instance) abort();
        if(compact_instances) compact_instances[i]=instance;
    }
    const size_t warmup=256u;
    for(size_t i=0;i<warmup;++i) sweep(mode);
    for(size_t i=0;i<count;++i) if(!guards[i].wait_draws || !guards[i].ticks[NORMAL] || !guards[i].ticks[RETREAT]) abort();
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
        if(mode==COMPACT) bt11p2d_destroy(compact_instances[i]);
        else if(bt11p3a_fini((bt11p2d_instance_t*)(backing+i*stride))!=BREEZE_ERROR_NONE) abort();
        if(guards[i].lifecycle_error) abort();
        for(size_t k=0;k<ACTION_COUNT;++k) if(guards[i].active[k]) abort();
    }
    const uint64_t destruction_checksum=application_checksum();
    printf("result,%s,%zu,%s,%zu,%zu,%" PRIu64 ",%.9f,%" PRIu64 ",%zu,%zu,%zu,%zu,%" PRIu64 ",%" PRIu64 "\n",
        argv[1],count,argv[3],sweeps,warmup,elapsed,(double)elapsed/(double)visits,total,
        breeze_tree_get_node_count(tree),state_bytes,sizeof(*guards),instance_bytes,checksum,destruction_checksum);
    printf("storage,%zu,%zu,%zu,%zu\n",stride,count*stride,compact_instances ? count*sizeof(*compact_instances) : 0,order ? count*sizeof(*order) : 0);
    breeze_tree_destroy(tree);
    free(compact_instances); free(backing); free(guards); free(order);
    return 0;
}
