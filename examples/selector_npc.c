// SPDX-License-Identifier: MIT
#include "selector_npc_model.h"
#include <stdio.h>

int main(void)
{
    breeze_tree_t* tree = npc_build(NULL);
    npc_t npc;
    npc_init(&npc,0);
    size_t stride = breeze_instance_get_storage_stride(tree);
    void* storage = malloc(stride);
    npc_require(storage != NULL);
    breeze_instance_t* instance = breeze_instance_init(tree,&npc,storage,stride);
    npc_require(instance != NULL);
    // Synthetic perception changes, not a physics or combat simulation.
    for (uint64_t frame=0; frame<96; ++frame) {
        npc_sample(&npc,frame,0);
        breeze_status_t result;
        npc_require(breeze_tick(instance,&result)==BREEZE_ERROR_NONE);
        npc_require(!npc.lifecycle_error);
        printf("Frame %2llu: ",(unsigned long long)frame);
        for (size_t k=0;k<ACTION_COUNT;++k) if (npc.active[k]) printf("%s ",npc_names[k]);
        printf("(status %d)\n",(int)result);
    }
    breeze_instance_destroy(instance);
    npc_require(!npc.lifecycle_error && npc.draws && npc.scores[LIGHT] && npc.scores[REST]);
    npc_require(npc.enters[RETREAT] && npc.enters[DEAD] && npc.enters[STUN]);
    uint32_t aborted=0;
    for (size_t k=0;k<ACTION_COUNT;++k) {
        npc_require(!npc.active[k] && npc.enters[k]==npc.exits[k]);
        aborted+=npc.aborts[k];
    }
    npc_require(aborted>0);
    printf("NPC lifecycle balanced; %u cancellations, %u RNG draws, stride %zu bytes\n",aborted,npc.draws,stride);
    free(storage); breeze_tree_destroy(tree);
    return 0;
}
