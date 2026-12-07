// SPDX-License-Identifier: MIT
#ifndef BREEZE_SELECTOR_NPC_MODEL_H
#define BREEZE_SELECTOR_NPC_MODEL_H
#include <breeze.h>
#include <breeze_inspect.h>
#include <stdlib.h>
#include <stdint.h>

typedef enum {
    DEAD, STUN, RETREAT, COVER, RELOAD, FLANK, LIGHT, HEAVY, SPECIAL,
    INVESTIGATE, PATROL, REST, LOOK, WANDER, ACTION_COUNT
} npc_action_t;
static const char* const npc_names[] = {
    "Death", "RecoverFromStun", "Retreat", "TakeCover", "Reload", "Flank",
    "LightAttack", "HeavyAttack", "SpecialAttack", "InvestigateNoise", "Patrol",
    "Rest", "LookAround", "Wander"
};
typedef struct {
    uint32_t rng, draws, phase;
    uint32_t enters[ACTION_COUNT], ticks[ACTION_COUNT], exits[ACTION_COUNT], aborts[ACTION_COUNT];
    uint32_t scores[ACTION_COUNT];
    bool active[ACTION_COUNT], lifecycle_error;
} npc_t;
static void npc_require(bool ok) { if (!ok) abort(); }
static void npc_sample(npc_t* n, uint64_t frame, size_t index)
{
    n->phase = (uint32_t)((frame + index % 32u) % 32u);
}
static void npc_init(npc_t* n, size_t i)
{
    *n = (npc_t){.rng = (uint32_t)i + 1u};
}
static uint32_t npc_random(void* context, const void* parameters)
{
    (void)parameters;
    npc_t* n = context;
    ++n->draws;
    // Full-period 32-bit LCG; reproducible independent per-agent state.
    n->rng = n->rng * UINT32_C(1664525) + UINT32_C(1013904223);
    return n->rng;
}
static bool npc_dead(void* context, const void* p)
{ (void)p; return ((npc_t*)context)->phase == 31; }
static bool npc_stunned(void* context, const void* p)
{ (void)p; return ((npc_t*)context)->phase == 30; }
static bool npc_enemy(void* context, const void* p)
{ (void)p; uint32_t q = ((npc_t*)context)->phase; return q >= 8 && q < 28; }
static double npc_score(void* context, const void* p)
{
    npc_t* n = context;
    npc_action_t k = *(const npc_action_t*)p;
    ++n->scores[k]; // Diagnostic counter only; does not influence decisions.
    switch (k) {
    case RETREAT: return n->phase >= 22 ? 1.1 : 0.1;
    case COVER: return n->phase >= 18 ? 0.85 : 0.2;
    case RELOAD: return n->phase >= 15 && n->phase < 18 ? 0.95 : 0.0;
    case FLANK: return n->phase >= 12 && n->phase < 15 ? 0.95 : 0.3;
    case LIGHT: return 0.8; // Score for the whole weighted attack subtree.
    case INVESTIGATE: return n->phase == 4 ? 0.9 : 0.0;
    case PATROL: return n->phase >= 5 && n->phase < 8 ? 0.8 : 0.2;
    case REST: return 0.6; // Score for the whole random idle subtree.
    default: abort();
    }
}
static void npc_enter(void* context, const void* p, void* state)
{
    npc_t* n = context; npc_action_t k = *(const npc_action_t*)p;
    if (n->active[k]) n->lifecycle_error = true;
    n->active[k] = true; ++n->enters[k]; *(uint32_t*)state = 0;
}
static breeze_status_t npc_tick(void* context, const void* p, void* state)
{
    npc_t* n = context; npc_action_t k = *(const npc_action_t*)p;
    if (!n->active[k]) n->lifecycle_error = true;
    ++n->ticks[k];
    uint32_t t = ++*(uint32_t*)state;
    if (k == DEAD || k == STUN || k == RETREAT || k == COVER) return BREEZE_RUNNING;
    if (k == SPECIAL && t == 1) return BREEZE_FAILURE;
    return t >= 3 ? BREEZE_SUCCESS : BREEZE_RUNNING;
}
static void npc_exit(void* context, const void* p, void* state, breeze_exit_reason_t reason)
{
    (void)state;
    npc_t* n = context; npc_action_t k = *(const npc_action_t*)p;
    if (!n->active[k]) n->lifecycle_error = true;
    n->active[k] = false; ++n->exits[k];
    if (reason == BREEZE_EXIT_ABORTED) ++n->aborts[k];
}
static void npc_action(breeze_builder_t* b, npc_action_t k)
{
    const breeze_action_desc_t d = {.enter=npc_enter,.tick=npc_tick,.exit=npc_exit,
        .parameters=&k,.state_size=sizeof(uint32_t),.state_alignment=_Alignof(uint32_t)};
    npc_require(breeze_builder_action_copy(b,&d,sizeof(k)));
    npc_require(breeze_builder_set_node_name(b,npc_names[k]));
}
static void npc_utility(breeze_builder_t* b, size_t ordinal, npc_action_t k)
{
    npc_require(breeze_builder_set_child_utility_copy(b,ordinal,npc_score,&k,sizeof(k)));
}
static breeze_tree_t* npc_build(const breeze_allocator_t* a)
{
    breeze_builder_t* b = a ? breeze_builder_create_with_allocator(a) : breeze_builder_create();
    npc_require(b != NULL);
    const breeze_random_selector_desc_t random = {.random=npc_random};
    const breeze_utility_selector_desc_t reactive = {.policy=BREEZE_COMPOSITE_REACTIVE,.switch_threshold=0.15};
    const breeze_utility_selector_desc_t memory = {.policy=BREEZE_COMPOSITE_MEMORY};
    npc_require(breeze_builder_selector(b,BREEZE_COMPOSITE_REACTIVE));
        npc_require(breeze_builder_sequence(b,BREEZE_COMPOSITE_REACTIVE));
            npc_require(breeze_builder_condition(b,npc_dead,NULL)); npc_action(b,DEAD);
        npc_require(breeze_builder_end(b));
        npc_require(breeze_builder_sequence(b,BREEZE_COMPOSITE_REACTIVE));
            npc_require(breeze_builder_condition(b,npc_stunned,NULL)); npc_action(b,STUN);
        npc_require(breeze_builder_end(b));
        npc_require(breeze_builder_sequence(b,BREEZE_COMPOSITE_REACTIVE));
            npc_require(breeze_builder_condition(b,npc_enemy,NULL));
            npc_require(breeze_builder_utility_selector(b,&reactive));
                npc_action(b,RETREAT); npc_utility(b,0,RETREAT);
                npc_action(b,COVER); npc_utility(b,1,COVER);
                npc_action(b,RELOAD); npc_utility(b,2,RELOAD);
                npc_action(b,FLANK); npc_utility(b,3,FLANK);
                npc_require(breeze_builder_weighted_selector(b,&random));
                    npc_action(b,LIGHT); npc_require(breeze_builder_set_child_weight(b,0,60));
                    npc_action(b,HEAVY); npc_require(breeze_builder_set_child_weight(b,1,25));
                    npc_action(b,SPECIAL); npc_require(breeze_builder_set_child_weight(b,2,15));
                npc_require(breeze_builder_end(b)); npc_utility(b,4,LIGHT);
            npc_require(breeze_builder_end(b));
        npc_require(breeze_builder_end(b));
        npc_require(breeze_builder_utility_selector(b,&memory));
            npc_action(b,INVESTIGATE); npc_utility(b,0,INVESTIGATE);
            npc_action(b,PATROL); npc_utility(b,1,PATROL);
            npc_require(breeze_builder_random_selector(b,&random));
                npc_action(b,REST); npc_action(b,LOOK); npc_action(b,WANDER);
            npc_require(breeze_builder_end(b)); npc_utility(b,2,REST);
        npc_require(breeze_builder_end(b));
    npc_require(breeze_builder_end(b));
    breeze_tree_t* tree = a ? breeze_builder_build_with_allocator(b,a) : breeze_builder_build(b);
    breeze_builder_destroy(b); npc_require(tree != NULL); return tree;
}
#endif
