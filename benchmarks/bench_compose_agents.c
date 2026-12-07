// SPDX-License-Identifier: MIT
#include "bt106_helpers.h"
#include <string.h>
#include "ubench.h"

static breeze_tree_t* make_guard(void)
{
    const char* mode = getenv("BREEZE_BENCH_COMPOSE");
    if (!mode || !strcmp(mode, "direct")) return create_tree(true);
#ifdef BT106_COMPOSITION
    if (!strcmp(mode, "composed")) {
        breeze_tree_t* parts[5] = {0};
        create_library(parts);
        breeze_tree_t* tree = make_archetype(parts, 31u, true);
        destroy_library(parts);
        return tree;
    }
#endif
    abort();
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
    tree=make_guard(); population=calloc(count,sizeof(*population));
    instances=calloc(count,sizeof(*instances)); order=malloc(count*sizeof(*order));
    if (!tree || !population || !instances || !order) goto cleanup;
    if (breeze_tree_get_node_count(tree)!=32u) goto cleanup;
    print_layout("guard",tree);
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

    for (unsigned i=0;i<256u;++i) sweep();
    for (size_t i=0;i<count;++i) if (!population[i].wait_draws || !population[i].ticks[NORMAL] || !population[i].ticks[RETREAT]) goto cleanup;
    printf("fixture,%zu,%zu,%zu,%zu,%zu,%zu\n",count,sweeps,breeze_tree_get_node_count(tree),breeze_tree_get_instance_memory_size(tree),sizeof(*population),sizeof(*instances)+sizeof(*order));
    fflush(stdout);
    result=ubench_main(argc-3,argv+3);

cleanup:
    if (instances) for (size_t i=0;i<count;++i) {
        breeze_instance_destroy(instances[i]);
        if (population && population[i].lifecycle_error) result=EXIT_FAILURE;
    }
    free(order); free(instances); free(population); breeze_tree_destroy(tree);
    return result;
}
