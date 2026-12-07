// SPDX-License-Identifier: MIT
#include <breeze.h>
#include <breeze_std.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ubench.h"
#ifdef BREEZE_ENABLE_TRACE
#include <breeze_trace.h>
static volatile breeze_trace_event_t ring[1024];
static size_t event_count;
static void record(const breeze_instance_t* instance, const breeze_trace_event_t* event, void* context)
{
    (void)instance; (void)context;
    ring[event_count % 1024u] = *event;
    ++event_count;
}
#endif

typedef enum {
    PATH, MOVE, PATROL_DONE, RETREAT, SPECIAL_START, SPECIAL_DONE,
    NORMAL, SEARCH, IDLE, ACTION_COUNT
} action_t;

typedef struct {
    const char* name;
    double time;
    bool critical, visible, remembered, blocked, animation_done;
    uint32_t chance_sample, wait_sample;
    unsigned chance_draws, wait_draws;
    unsigned enters[ACTION_COUNT], ticks[ACTION_COUNT], exits[ACTION_COUNT];
    unsigned aborts[ACTION_COUNT];
    bool active[ACTION_COUNT], lifecycle_error;
} guard_t;

/* CHECK is deliberately enabled in Release builds as well. */
#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #expr); \
    goto cleanup; } } while (0)

static double clock_seconds(void* context, const void* parameters)
{
    (void)parameters;
    return ((guard_t*)context)->time;
}

/* Scripted independent streams make the example reproducible without rand(). */
static uint32_t chance_random(void* context, const void* parameters)
{
    (void)parameters;
    guard_t* guard = context;
    ++guard->chance_draws;
    return guard->chance_sample;
}

static uint32_t wait_random(void* context, const void* parameters)
{
    (void)parameters;
    guard_t* guard = context;
    ++guard->wait_draws;
    return guard->wait_sample;
}

#define PREDICATE(name, member) \
    static bool name(void* context, const void* parameters) \
    { (void)parameters; return ((guard_t*)context)->member; }
PREDICATE(critical, critical)
PREDICATE(visible, visible)
PREDICATE(remembered, remembered)
PREDICATE(blocked, blocked)
PREDICATE(animation_done, animation_done)
#undef PREDICATE

static void enter(void* context, const void* parameters, void* state)
{
    (void)state;
    guard_t* g = context;
    const action_t kind = *(const action_t*)parameters;
    if (g->active[kind]) g->lifecycle_error = true;
    g->active[kind] = true;
    ++g->enters[kind];
}

static breeze_status_t tick(void* context, const void* parameters, void* state)
{
    (void)state;
    guard_t* g = context;
    const action_t kind = *(const action_t*)parameters;
    if (!g->active[kind]) g->lifecycle_error = true;
    ++g->ticks[kind];
    switch (kind) {
    case PATH:
        return g->ticks[PATH] <= 2 ? BREEZE_FAILURE : BREEZE_SUCCESS;
    case RETREAT:
    case IDLE:
        return BREEZE_RUNNING;
    case SEARCH:
        if (g->ticks[SEARCH] <= 2) return BREEZE_SUCCESS;
        g->remembered = false;
        return BREEZE_FAILURE;
    default:
        return BREEZE_SUCCESS;
    }
}

static void leave(void* context, const void* parameters, void* state, breeze_exit_reason_t reason)
{
    (void)state;
    guard_t* g = context;
    const action_t kind = *(const action_t*)parameters;
    if (!g->active[kind]) g->lifecycle_error = true;
    g->active[kind] = false;
    ++g->exits[kind];
    if (reason == BREEZE_EXIT_ABORTED) ++g->aborts[kind];
}

static void action(breeze_builder_t* b, action_t kind)
{
    /* The local parameter is copied; it need not outlive this function. */
    const breeze_action_desc_t desc = {
        .enter = enter, .tick = tick, .exit = leave, .parameters = &kind,
    };
    breeze_builder_action_copy(b, &desc, sizeof(kind));
}

static breeze_tree_t* create_tree(void)
{
    breeze_builder_t* b = breeze_builder_create();
    if (!b) return NULL;
    /* Builder errors are sticky; check the final build. */
    breeze_builder_selector(b, BREEZE_COMPOSITE_REACTIVE);
        breeze_builder_sequence(b, BREEZE_COMPOSITE_REACTIVE);
            breeze_builder_condition(b, critical, NULL);
            breeze_builder_timeout_time(b, 1.0, clock_seconds, NULL);
                action(b, RETREAT);
            breeze_builder_end(b);
        breeze_builder_end(b);
        breeze_builder_sequence(b, BREEZE_COMPOSITE_REACTIVE);
            breeze_builder_condition(b, visible, NULL);
            breeze_builder_selector(b, BREEZE_COMPOSITE_REACTIVE);
                breeze_builder_cooldown_time(b, 5.0, clock_seconds, NULL);
                    breeze_builder_sequence(b, BREEZE_COMPOSITE_MEMORY);
                        breeze_builder_random_chance(b, &(breeze_std_random_chance_t){
                            .probability = 0.3, .random = chance_random});
                        action(b, SPECIAL_START);
                        breeze_builder_wait_until(b, &(breeze_std_predicate_t){.predicate = animation_done});
                        action(b, SPECIAL_DONE);
                    breeze_builder_end(b);
                breeze_builder_end(b);
                breeze_builder_sequence(b, BREEZE_COMPOSITE_MEMORY);
                    action(b, NORMAL);
                    breeze_builder_wait_time(b, &(breeze_std_wait_time_t){
                        .duration = 0.5, .clock = clock_seconds});
                breeze_builder_end(b);
            breeze_builder_end(b);
        breeze_builder_end(b);
        breeze_builder_sequence(b, BREEZE_COMPOSITE_REACTIVE);
            breeze_builder_condition(b, remembered, NULL);
            breeze_builder_timeout_time(b, 8.0, clock_seconds, NULL);
                breeze_builder_repeat_until_failure(b);
                    action(b, SEARCH);
                breeze_builder_end(b);
            breeze_builder_end(b);
        breeze_builder_end(b);
        breeze_builder_repeat_forever(b);
            breeze_builder_sequence(b, BREEZE_COMPOSITE_MEMORY);
                breeze_builder_timeout_time(b, 2.0, clock_seconds, NULL);
                    breeze_builder_retry_until_success(b);
                        action(b, PATH);
                    breeze_builder_end(b);
                breeze_builder_end(b);
                action(b, MOVE);
                breeze_builder_wait_while(b, &(breeze_std_predicate_t){.predicate = blocked});
                breeze_builder_random_wait_time(b, &(breeze_std_random_wait_time_t){
                    .minimum = 1.0, .maximum = 3.0, .clock = clock_seconds, .random = wait_random});
                action(b, PATROL_DONE);
            breeze_builder_end(b);
        breeze_builder_end(b);
        action(b, IDLE);
    breeze_builder_end(b);
    breeze_tree_t* tree = breeze_builder_build(b);
    if (!tree) fprintf(stderr, "Build failed: %s\n", breeze_error_string(breeze_builder_get_error(b)));
    breeze_builder_destroy(b);
    return tree;
}


static guard_t* population;
static breeze_instance_t** instances;
static size_t* order;
static size_t count, sweeps;
static breeze_tree_t* tree;
static volatile breeze_status_t sink;
static void sweep(void)
{
    for (size_t i=0;i<count;++i) {
        size_t j=order[i];
        guard_t* g=&population[j];
        g->time += .25;
        unsigned phase=(unsigned)((uint64_t)(g->time*4.0)%128u);
        g->visible=phase>=32u && phase<80u;
        g->critical=phase>=56u && phase<64u;
        if (phase==80u) { g->remembered=true; g->ticks[SEARCH]=0; }
        g->blocked=phase<4u;
        g->animation_done=(phase%4u)==0u;
        breeze_status_t status;
        if (breeze_tick(instances[j],&status)!=BREEZE_ERROR_NONE || g->lifecycle_error ||
            (status!=BREEZE_RUNNING && status!=BREEZE_SUCCESS)) abort();
        sink=status;
    }
}
UBENCH(agents,sweep) { for (size_t i=0;i<sweeps;++i) sweep(); }
UBENCH_STATE();
int main(int argc,const char* const argv[])
{
    if (argc<4 || strcmp(argv[1],"advanced")) return EXIT_FAILURE;
    char* end; unsigned long n=strtoul(argv[2],&end,10);
    if (*end || end==argv[2] || !n || n>100000ul ||
        (strcmp(argv[3],"sequential") && strcmp(argv[3],"shuffled"))) return EXIT_FAILURE;
    count=(size_t)n; sweeps=(4096u+count-1u)/count;
    if (sweeps>1) sweeps=((sweeps+127u)/128u)*128u;
    int result=EXIT_FAILURE;
    tree=create_tree(); population=calloc(count,sizeof(*population));
    instances=calloc(count,sizeof(*instances)); order=malloc(count*sizeof(*order));
    if (!tree || !population || !instances || !order) goto cleanup;
    for (size_t i=0;i<count;++i) {
        population[i].time=(double)(i%128u)*.25;
        population[i].chance_sample=(i%2u)?UINT32_MAX:0;
        population[i].wait_sample=(uint32_t)i*UINT32_C(2654435761);
        instances[i]=breeze_instance_create(tree,&population[i]);
        if (!instances[i]) goto cleanup;
        order[i]=i;
    }
    if (!strcmp(argv[3],"shuffled")) {
        uint32_t seed=UINT32_C(0x9e3779b9);
        for (size_t i=count;i>1;--i) {
            seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
            size_t j=(size_t)seed%i, tmp=order[i-1]; order[i-1]=order[j]; order[j]=tmp;
        }
    }
#ifdef BREEZE_ENABLE_TRACE
    const char* mode = getenv("BREEZE_BENCH_TRACE");
    if (mode && strcmp(mode,"none")) {
        if (strcmp(mode,"one") && strcmp(mode,"all")) goto cleanup;
        size_t attached = strcmp(mode,"one") ? count : 1u;
        for (size_t i=0;i<attached;++i)
            if (breeze_instance_set_trace(instances[i],record,NULL)) goto cleanup;
    }
#endif
    for (unsigned i=0;i<256u;++i) sweep();
    for (size_t i=0;i<count;++i) if (!population[i].wait_draws || !population[i].ticks[NORMAL] || !population[i].ticks[RETREAT]) goto cleanup;
    printf("fixture,%zu,%zu,%zu,%zu,%zu,%zu\n",count,sweeps,breeze_tree_get_node_count(tree),breeze_tree_get_instance_memory_size(tree),sizeof(*population),sizeof(*instances)+sizeof(*order));
    fflush(stdout);
    result=ubench_main(argc-3,argv+3);
#ifdef BREEZE_ENABLE_TRACE
    if (mode && strcmp(mode,"none")) {
        if (!event_count) result=EXIT_FAILURE;
        printf("events,%zu,%d\n",event_count,(int)ring[(event_count-1u)%1024u].kind);
    } else if (event_count) result=EXIT_FAILURE;
#endif
cleanup:
    if (instances) for (size_t i=0;i<count;++i) {
        breeze_instance_destroy(instances[i]);
        if (population && population[i].lifecycle_error) result=EXIT_FAILURE;
    }
    free(order); free(instances); free(population); breeze_tree_destroy(tree);
    return result;
}
