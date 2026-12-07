// SPDX-License-Identifier: MIT
#define _GNU_SOURCE
#include "bt106_guard_model.h"
#include "bt11p1_leaf.h"
#include "bt11p2_specialized.h"
#include "bt11p2c.h"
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

typedef enum { INDEX, INLINE_CONDITION, DIRECT_CONDITION, INDIRECT_CONDITION,
    STATE_MACHINE, CONDITION, RUNNING, MEMORY, REACTIVE, INPUTS, ADVANCED, SPECIALIZED, CALLBACKS, CONSTANTS, OFFSETS } mode_t_ceiling;
static const char* const names[] = {"index", "inline_condition", "direct_condition",
    "indirect_condition", "state_machine", "condition", "running", "memory", "reactive",
    "advanced_inputs", "advanced", "specialized", "callbacks", "constants", "offsets"};
static size_t count;
static size_t* order;
static ceiling_agent_t* agents;
static guard_t* guards;
static breeze_instance_t** instances;
static breeze_tree_t* tree;
static breeze_condition_fn callback;
static volatile uint64_t sink;
static uint64_t total;
static bool yes(void* context, const void* parameters)
{
    (void)context; (void)parameters; return true;
}
static void add_running(breeze_builder_t* b)
{
    const breeze_action_desc_t desc = {.tick = ceiling_running};
    breeze_builder_action(b, &desc);
}
static breeze_tree_t* make_tree(mode_t_ceiling mode)
{
    if (mode >= ADVANCED) return bt11p2b_create_tree();
    breeze_builder_t* b = breeze_builder_create();
    if (!b) return NULL;
    switch (mode) {
    case CONDITION: breeze_builder_condition(b, ceiling_condition, NULL); break;
    case RUNNING: add_running(b); break;
    case MEMORY:
        breeze_builder_sequence(b, BREEZE_COMPOSITE_MEMORY);
        for (unsigned i=0; i<64; ++i) breeze_builder_condition(b, yes, NULL);
        add_running(b); breeze_builder_end(b); break;
    case REACTIVE:
        breeze_builder_selector(b, BREEZE_COMPOSITE_REACTIVE);
        breeze_builder_sequence(b, BREEZE_COMPOSITE_REACTIVE);
        breeze_builder_condition(b, ceiling_condition, NULL);
        add_running(b); breeze_builder_end(b);
        add_running(b); breeze_builder_end(b); break;
    default: abort();
    }
    breeze_tree_t* result = breeze_builder_build(b);
    breeze_builder_destroy(b);
    return result;
}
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
/* Separate loops: no workload switch within the measured population traversal. */
#define LOOP(body) for (size_t i=0; i<count; ++i) { size_t j=order[i]; body; }
static void sweep(mode_t_ceiling mode)
{
    uint64_t sum=0;
    switch (mode) {
    case INDEX: LOOP(sum += j); break;
    case INLINE_CONDITION: LOOP(agents[j].phase=(agents[j].phase+1u)%32u; sum += agents[j].phase<16u); break;
    case DIRECT_CONDITION: LOOP(agents[j].phase=(agents[j].phase+1u)%32u; sum += ceiling_condition(&agents[j],NULL)); break;
    case INDIRECT_CONDITION: LOOP(agents[j].phase=(agents[j].phase+1u)%32u; sum += callback(&agents[j],NULL)); break;
    case STATE_MACHINE: LOOP(agents[j].phase=(agents[j].phase+1u)%32u; ++agents[j].ticks; sum += agents[j].phase<16u); break;
    case CONDITION:
        LOOP(agents[j].phase=(agents[j].phase+1u)%32u;
             breeze_status_t status;
             if (breeze_tick(instances[j], &status)!=BREEZE_ERROR_NONE ||
                 status!=(agents[j].phase<16u?BREEZE_SUCCESS:BREEZE_FAILURE)) abort();
             sum += status==BREEZE_SUCCESS); break;
    case RUNNING: case MEMORY: case REACTIVE:
        LOOP(agents[j].phase=(agents[j].phase+1u)%32u;
             breeze_status_t status;
             if (breeze_tick(instances[j], &status)!=BREEZE_ERROR_NONE || status!=BREEZE_RUNNING) abort();
             sum += status==BREEZE_RUNNING); break;
    case INPUTS: LOOP(update_guard(&guards[j]); sum += guards[j].visible); break;
    case ADVANCED: LOOP(update_guard(&guards[j]); breeze_status_t status;
             if (breeze_tick(instances[j],&status)!=BREEZE_ERROR_NONE || guards[j].lifecycle_error ||
                 (status!=BREEZE_RUNNING && status!=BREEZE_SUCCESS)) abort(); sum += status==BREEZE_SUCCESS); break;
    case SPECIALIZED: LOOP(update_guard(&guards[j]); breeze_status_t status;
             if (bt11p2_tick(instances[j],&status)!=BREEZE_ERROR_NONE || guards[j].lifecycle_error ||
                 (status!=BREEZE_RUNNING && status!=BREEZE_SUCCESS)) abort(); sum += status==BREEZE_SUCCESS); break;
    case CALLBACKS: LOOP(update_guard(&guards[j]); breeze_status_t status;
             if (bt11p2b_tick_a(instances[j],&status)!=BREEZE_ERROR_NONE || guards[j].lifecycle_error ||
                 (status!=BREEZE_RUNNING && status!=BREEZE_SUCCESS)) abort(); sum += status==BREEZE_SUCCESS); break;
    case CONSTANTS: LOOP(update_guard(&guards[j]); breeze_status_t status;
             if (bt11p2b_tick_b(instances[j],&status)!=BREEZE_ERROR_NONE || guards[j].lifecycle_error ||
                 (status!=BREEZE_RUNNING && status!=BREEZE_SUCCESS)) abort(); sum += status==BREEZE_SUCCESS); break;
    case OFFSETS: LOOP(update_guard(&guards[j]); breeze_status_t status;
             if (bt11p2c_tick(instances[j],&status)!=BREEZE_ERROR_NONE || guards[j].lifecycle_error ||
                 (status!=BREEZE_RUNNING && status!=BREEZE_SUCCESS)) abort(); sum += status==BREEZE_SUCCESS); break;
    }
    total+=sum; sink=total;
}
#undef LOOP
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
int main(int argc, char** argv)
{
    if (argc!=6) { fprintf(stderr,"usage: %s workload count sequential|shuffled sweeps timing|counters\n",argv[0]); return 1; }
    size_t m=0; while(m<sizeof(names)/sizeof(*names) && strcmp(names[m],argv[1])) ++m;
    if(m==sizeof(names)/sizeof(*names)) return 1;
    mode_t_ceiling mode=(mode_t_ceiling)m;
    count=number(argv[2],1000000); size_t sweeps=number(argv[4],10000000);
    bool shuffled=!strcmp(argv[3],"shuffled"), profile=!strcmp(argv[5],"counters");
    if ((!shuffled && strcmp(argv[3],"sequential")) || (!profile && strcmp(argv[5],"timing"))) return 1;
    order=malloc(count*sizeof(*order)); if(!order) return 1;
    for(size_t i=0;i<count;++i) order[i]=i;
    if(shuffled) { uint32_t seed=UINT32_C(0x9e3779b9); for(size_t i=count;i>1;--i) { seed^=seed<<13; seed^=seed>>17; seed^=seed<<5; size_t j=(size_t)seed%i,tmp=order[i-1]; order[i-1]=order[j];order[j]=tmp; } }
    if(mode==INPUTS || (mode>=ADVANCED)) { guards=calloc(count,sizeof(*guards)); if(!guards) return 1; for(size_t i=0;i<count;++i) { guards[i].time=(double)(i%128u)*.25; guards[i].chance_sample=(i%2u)?UINT32_MAX:0; guards[i].wait_sample=(uint32_t)i*UINT32_C(2654435761); } }
    else if(mode!=INDEX) { agents=calloc(count,sizeof(*agents)); if(!agents) return 1; for(size_t i=0;i<count;++i) agents[i].phase=(unsigned)(i%32u); }
    callback=ceiling_callback();
    if((mode>=CONDITION && mode<=REACTIVE)||(mode>=ADVANCED)) { tree=make_tree(mode); if(mode>=ADVANCED && !bt11p2c_compatible(tree)) abort(); instances=calloc(count,sizeof(*instances)); if(!tree||!instances) return 1; for(size_t i=0;i<count;++i) { instances[i]=breeze_instance_create(tree,(mode>=ADVANCED)?(void*)&guards[i]:(void*)&agents[i]); if(!instances[i]) return 1; } }
    size_t warmup=((mode>=ADVANCED)||mode==INPUTS)?256u:8u;
    for(size_t i=0;i<warmup;++i) sweep(mode);
    if((mode>=ADVANCED)) for(size_t i=0;i<count;++i) if(!guards[i].wait_draws||!guards[i].ticks[NORMAL]||!guards[i].ticks[RETREAT]) abort();
    total=0;
#ifdef __linux__
    if(profile) counters_start();
#else
    if(profile) fprintf(stderr,"hardware counters unavailable on this platform\n");
#endif
    uint64_t start=now_ns(); for(size_t i=0;i<sweeps;++i) sweep(mode); uint64_t elapsed=now_ns()-start;
    uint64_t visits=(uint64_t)count*(uint64_t)sweeps;
#ifdef __linux__
    if(profile) counters_stop(visits);
#endif
    printf("result,%s,%zu,%s,%zu,%zu,%" PRIu64 ",%.9f,%" PRIu64 ",%zu,%zu,%zu\n",argv[1],count,argv[3],sweeps,warmup,elapsed,(double)elapsed/(double)visits,total,tree?breeze_tree_get_node_count(tree):0,tree?breeze_tree_get_instance_memory_size(tree):0,guards?sizeof(*guards):agents?sizeof(*agents):0);
    if(mode==RUNNING || mode==MEMORY || mode==REACTIVE || mode==STATE_MACHINE)
        for(size_t i=0;i<count;++i) if(agents[i].ticks!=(unsigned)(warmup+sweeps)) abort();
    if(instances) for(size_t i=0;i<count;++i) { breeze_instance_destroy(instances[i]); if(guards && guards[i].lifecycle_error) abort(); }
    breeze_tree_destroy(tree); free(instances);free(guards);free(agents);free(order); return 0;
}
