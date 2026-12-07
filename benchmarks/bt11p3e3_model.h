// SPDX-License-Identifier: MIT
#ifndef BREEZE_EXAMPLE_ADVANCED_GUARD_MODEL_H
#define BREEZE_EXAMPLE_ADVANCED_GUARD_MODEL_H

#include <breeze.h>
#include <breeze_std.h>
#include <breeze_inspect.h>
#include <stdio.h>
#include <stdlib.h>

typedef enum {
    PATH, MOVE, PATROL_DONE, RETREAT, SPECIAL_START, SPECIAL_DONE,
    NORMAL, SEARCH, IDLE, ACTION_COUNT
} action_t;

/* 0: original narrow, 1: pointer to inline diagnostics, 2: split diagnostics. */
#ifndef BT11P3E3_LAYOUT
#define BT11P3E3_LAYOUT 0
#endif
#if BT11P3E3_LAYOUT == 0
typedef struct {
    const char* name;
    double time;
    uint32_t chance_sample, wait_sample;
    uint16_t chance_draws, wait_draws;
    uint16_t enters[ACTION_COUNT], ticks[ACTION_COUNT], exits[ACTION_COUNT];
    uint16_t aborts[ACTION_COUNT];
    bool critical, visible, remembered, blocked, animation_done;
    bool active[ACTION_COUNT], lifecycle_error;
} guard_t;
#define GDIAG(g) (g)
#else
typedef struct {
    uint16_t chance_draws, wait_draws;
    uint16_t enters[ACTION_COUNT], ticks[ACTION_COUNT], exits[ACTION_COUNT];
    uint16_t aborts[ACTION_COUNT];
    bool active[ACTION_COUNT];
} guard_diag_t;
typedef struct {
    const char* name;
    double time;
    uint32_t chance_sample, wait_sample;
    guard_diag_t* diagnostics;
    bool critical, visible, remembered, blocked, animation_done, lifecycle_error;
#if BT11P3E3_LAYOUT == 1
    guard_diag_t inline_diag;
#endif
} guard_t;
#define GDIAG(g) ((g)->diagnostics)
static inline void guard_bind(guard_t* g, guard_diag_t* d)
{
#if BT11P3E3_LAYOUT == 1
    (void)d;
    g->diagnostics = &g->inline_diag;
#else
    g->diagnostics = d;
#endif
    *g->diagnostics = (guard_diag_t){0};
}
_Static_assert(sizeof(guard_diag_t)==86,"diagnostic size");
#endif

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
    ++GDIAG(guard)->chance_draws;
    return guard->chance_sample;
}

static uint32_t wait_random(void* context, const void* parameters)
{
    (void)parameters;
    guard_t* guard = context;
    ++GDIAG(guard)->wait_draws;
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
    if (GDIAG(g)->active[kind]) g->lifecycle_error = true;
    GDIAG(g)->active[kind] = true;
    ++GDIAG(g)->enters[kind];
}

static breeze_status_t tick(void* context, const void* parameters, void* state)
{
    (void)state;
    guard_t* g = context;
    const action_t kind = *(const action_t*)parameters;
    if (!GDIAG(g)->active[kind]) g->lifecycle_error = true;
    ++GDIAG(g)->ticks[kind];
    switch (kind) {
    case PATH:
        return GDIAG(g)->ticks[PATH] <= 2 ? BREEZE_FAILURE : BREEZE_SUCCESS;
    case RETREAT:
    case IDLE:
        return BREEZE_RUNNING;
    case SEARCH:
        if (GDIAG(g)->ticks[SEARCH] <= 2) return BREEZE_SUCCESS;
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
    if (!GDIAG(g)->active[kind]) g->lifecycle_error = true;
    GDIAG(g)->active[kind] = false;
    ++GDIAG(g)->exits[kind];
    if (reason == BREEZE_EXIT_ABORTED) ++GDIAG(g)->aborts[kind];
}

static void action(breeze_builder_t* b, action_t kind)
{
    /* The local parameter is copied; it need not outlive this function. */
    const breeze_action_desc_t desc = {
        .enter = enter, .tick = tick, .exit = leave, .parameters = &kind,
    };
    breeze_builder_action_copy(b, &desc, sizeof(kind));
}

static void build_retreat(breeze_builder_t* b, bool named)
{
    breeze_builder_sequence(b, BREEZE_COMPOSITE_REACTIVE);
    if (named) breeze_builder_set_node_name(b, "EmergencyRetreat");
        breeze_builder_condition(b, critical, NULL);
        if (named) breeze_builder_set_node_name(b, "CriticalHealth");
        breeze_builder_timeout_time(b, 1.0, clock_seconds, NULL);
        if (named) breeze_builder_set_node_name(b, "RetreatDeadline");
            action(b, RETREAT);
            if (named) breeze_builder_set_node_name(b, "Retreat");
        breeze_builder_end(b);
    breeze_builder_end(b);
}

static void build_combat(breeze_builder_t* b, bool named)
{
    breeze_builder_sequence(b, BREEZE_COMPOSITE_REACTIVE);
    if (named) breeze_builder_set_node_name(b, "Combat");
        breeze_builder_condition(b, visible, NULL);
        if (named) breeze_builder_set_node_name(b, "EnemyVisible");
        breeze_builder_selector(b, BREEZE_COMPOSITE_REACTIVE);
        if (named) breeze_builder_set_node_name(b, "AttackSelection");
            breeze_builder_cooldown_time(b, 5.0, clock_seconds, NULL);
            if (named) breeze_builder_set_node_name(b, "SpecialCooldown");
                breeze_builder_sequence(b, BREEZE_COMPOSITE_MEMORY);
                if (named) breeze_builder_set_node_name(b, "SpecialAttack");
                    breeze_builder_random_chance(b, &(breeze_std_random_chance_t){
                        .probability = 0.3, .random = chance_random});
                    if (named) breeze_builder_set_node_name(b, "ChooseSpecial");
                    action(b, SPECIAL_START);
                    if (named) breeze_builder_set_node_name(b, "StartSpecialAttack");
                    breeze_builder_wait_until(b, &(breeze_std_predicate_t){.predicate = animation_done});
                    if (named) breeze_builder_set_node_name(b, "AnimationFinished");
                    action(b, SPECIAL_DONE);
                    if (named) breeze_builder_set_node_name(b, "CompleteSpecialAttack");
                breeze_builder_end(b);
            breeze_builder_end(b);
            breeze_builder_sequence(b, BREEZE_COMPOSITE_MEMORY);
            if (named) breeze_builder_set_node_name(b, "NormalAttackSequence");
                action(b, NORMAL);
                if (named) breeze_builder_set_node_name(b, "NormalAttack");
                breeze_builder_wait_time(b, &(breeze_std_wait_time_t){
                    .duration = 0.5, .clock = clock_seconds});
                if (named) breeze_builder_set_node_name(b, "AttackRecovery");
            breeze_builder_end(b);
        breeze_builder_end(b);
    breeze_builder_end(b);
}

static void build_search(breeze_builder_t* b, bool named)
{
    breeze_builder_sequence(b, BREEZE_COMPOSITE_REACTIVE);
    if (named) breeze_builder_set_node_name(b, "Search");
        breeze_builder_condition(b, remembered, NULL);
        if (named) breeze_builder_set_node_name(b, "HasRememberedLocation");
        breeze_builder_timeout_time(b, 8.0, clock_seconds, NULL);
        if (named) breeze_builder_set_node_name(b, "SearchDeadline");
            breeze_builder_repeat_until_failure(b);
            if (named) breeze_builder_set_node_name(b, "SearchLocations");
                action(b, SEARCH);
                if (named) breeze_builder_set_node_name(b, "SearchNextLocation");
            breeze_builder_end(b);
        breeze_builder_end(b);
    breeze_builder_end(b);
}

static void build_patrol(breeze_builder_t* b, bool named)
{
    breeze_builder_repeat_forever(b);
    if (named) breeze_builder_set_node_name(b, "Patrol");
        breeze_builder_sequence(b, BREEZE_COMPOSITE_MEMORY);
        if (named) breeze_builder_set_node_name(b, "PatrolSequence");
            breeze_builder_timeout_time(b, 2.0, clock_seconds, NULL);
            if (named) breeze_builder_set_node_name(b, "PathDeadline");
                breeze_builder_retry_until_success(b);
                if (named) breeze_builder_set_node_name(b, "RetryPath");
                    action(b, PATH);
                    if (named) breeze_builder_set_node_name(b, "FindPatrolPoint");
                breeze_builder_end(b);
            breeze_builder_end(b);
            action(b, MOVE);
            if (named) breeze_builder_set_node_name(b, "MoveToPatrolPoint");
            breeze_builder_wait_while(b, &(breeze_std_predicate_t){.predicate = blocked});
            if (named) breeze_builder_set_node_name(b, "WaitForRoute");
            breeze_builder_random_wait_time(b, &(breeze_std_random_wait_time_t){
                .minimum = 1.0, .maximum = 3.0, .clock = clock_seconds, .random = wait_random});
            if (named) breeze_builder_set_node_name(b, "PatrolPause");
            action(b, PATROL_DONE);
            if (named) breeze_builder_set_node_name(b, "CompletePatrol");
        breeze_builder_end(b);
    breeze_builder_end(b);
}

static void build_idle(breeze_builder_t* b, bool named)
{
    action(b, IDLE);
    if (named) breeze_builder_set_node_name(b, "Idle");
}

static inline breeze_tree_t* create_tree(bool named)
{
    breeze_builder_t* b = breeze_builder_create();
    if (!b) return NULL;
    /* Builder errors are sticky; check the final build. */
    breeze_builder_selector(b, BREEZE_COMPOSITE_REACTIVE);
    if (named) breeze_builder_set_node_name(b, "GuardAI");
    build_retreat(b, named);
    build_combat(b, named);
    build_search(b, named);
    build_patrol(b, named);
    build_idle(b, named);
    breeze_builder_end(b);
    breeze_tree_t* tree = breeze_builder_build(b);
    if (!tree) fprintf(stderr, "Build failed: %s\n", breeze_error_string(breeze_builder_get_error(b)));
    breeze_builder_destroy(b);
    return tree;
}

#endif
