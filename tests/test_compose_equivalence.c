// SPDX-License-Identifier: MIT
#include "unity.h"
#include "breeze_trace.h"
#include "../examples/advanced_guard_model.h"
#include <string.h>

/* The direct oracle is the existing advanced guard example. The modular
 * fixture builds each branch independently, then composes it twice across
 * generations, destroying sources before finalization. */
static void branch_0(breeze_builder_t* b, bool named)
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

static void branch_1(breeze_builder_t* b, bool named)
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

static void branch_2(breeze_builder_t* b, bool named)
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

static void branch_3(breeze_builder_t* b, bool named)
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

static void branch_4(breeze_builder_t* b, bool named)
{
    action(b, IDLE);
    if (named) breeze_builder_set_node_name(b, "Idle");
}

typedef void (*branch_fn)(breeze_builder_t*, bool);

static breeze_tree_t* modular_guard(void)
{
    const branch_fn branches[] = {branch_0, branch_1, branch_2, branch_3, branch_4};
    breeze_builder_t* b = breeze_builder_create();
    breeze_builder_t* part = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(b);
    TEST_ASSERT_NOT_NULL(part);
    TEST_ASSERT_TRUE(breeze_builder_selector(b, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(b, "GuardAI"));
    for (size_t i = 0; i < sizeof(branches)/sizeof(branches[0]); ++i) {
        branches[i](part, true);
        breeze_tree_t* source = breeze_builder_build(part);
        TEST_ASSERT_NOT_NULL(source);
        breeze_builder_reset(part);
        TEST_ASSERT_TRUE(breeze_builder_append_tree(b, source));
        breeze_tree_destroy(source);
    }
    TEST_ASSERT_TRUE(breeze_builder_end(b));
    breeze_tree_t* first = breeze_builder_build(b);
    TEST_ASSERT_NOT_NULL(first);
    breeze_builder_reset(b);
    TEST_ASSERT_TRUE(breeze_builder_append_tree(b, first));
    breeze_tree_destroy(first);
    breeze_tree_t* result = breeze_builder_build(b);
    TEST_ASSERT_NOT_NULL(result);
    breeze_builder_destroy(part);
    breeze_builder_destroy(b);
    return result;
}

#define EQ(a,b) TEST_ASSERT_EQUAL_UINT64((uint64_t)(a), (uint64_t)(b))
#define OK(expr) TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, (expr))

static void compare_definitions(const breeze_tree_t* a, const breeze_tree_t* b)
{
    EQ(breeze_tree_get_node_count(a), breeze_tree_get_node_count(b));
    EQ(breeze_tree_get_instance_memory_size(a), breeze_tree_get_instance_memory_size(b));
    for (size_t i = 0; i < breeze_tree_get_node_count(a); ++i) {
        breeze_node_info_t x, y;
        OK(breeze_tree_inspect_node(a, i, &x));
        OK(breeze_tree_inspect_node(b, i, &y));
        EQ(x.kind, y.kind); EQ(x.subtree_end, y.subtree_end); EQ(x.has_state, y.has_state);
        EQ(x.id, y.id);
        EQ(x.name != NULL, y.name != NULL);
        if (x.name) TEST_ASSERT_EQUAL_STRING(x.name, y.name);
        switch (x.kind) {
        case BREEZE_INSPECT_ACTION:
            EQ(x.config.action.state_size, y.config.action.state_size);
            EQ(x.config.action.state_alignment, y.config.action.state_alignment); break;
        case BREEZE_INSPECT_SEQUENCE: case BREEZE_INSPECT_SELECTOR:
            EQ(x.config.composite_policy, y.config.composite_policy); break;
        case BREEZE_INSPECT_PARALLEL: EQ(x.config.parallel_policy, y.config.parallel_policy); break;
        case BREEZE_INSPECT_REPEAT: case BREEZE_INSPECT_RETRY:
        case BREEZE_INSPECT_TIMEOUT: case BREEZE_INSPECT_COOLDOWN:
            EQ(x.config.count, y.config.count); break;
        case BREEZE_INSPECT_TIMEOUT_TIME: case BREEZE_INSPECT_COOLDOWN_TIME:
            TEST_ASSERT_TRUE(x.config.duration == y.config.duration); break;
        default: break;
        }
    }
}

static void compare_states(const breeze_instance_t* a, const breeze_instance_t* b)
{
    for (size_t i = 0; i < breeze_tree_get_node_count(breeze_instance_get_tree(a)); ++i) {
        breeze_node_state_info_t x, y;
        OK(breeze_instance_inspect_node(a, i, &x));
        OK(breeze_instance_inspect_node(b, i, &y));
        EQ(x.kind, y.kind);
        switch (x.kind) {
        case BREEZE_INSPECT_STATE_NONE: break;
        case BREEZE_INSPECT_STATE_ACTION: EQ(x.state.action_active, y.state.action_active); break;
        case BREEZE_INSPECT_STATE_COMPOSITE: EQ(x.state.running_child, y.state.running_child); break;
        case BREEZE_INSPECT_STATE_PARALLEL:
            EQ(x.state.parallel_child_count, y.state.parallel_child_count);
            for (size_t j = 0; j < x.state.parallel_child_count; ++j) {
                breeze_inspect_child_state_t u, v;
                OK(breeze_instance_inspect_parallel_child(a, i, j, &u));
                OK(breeze_instance_inspect_parallel_child(b, i, j, &v));
                EQ(u, v);
            }
            break;
        case BREEZE_INSPECT_STATE_REPETITION: EQ(x.state.completed, y.state.completed); break;
        case BREEZE_INSPECT_STATE_TIMEOUT: EQ(x.state.evaluated, y.state.evaluated); break;
        case BREEZE_INSPECT_STATE_COOLDOWN: EQ(x.state.remaining, y.state.remaining); break;
        case BREEZE_INSPECT_STATE_TIMEOUT_TIME:
            EQ(x.state.timeout_time.active, y.state.timeout_time.active);
            if (x.state.timeout_time.active) {
                TEST_ASSERT_TRUE(x.state.timeout_time.started == y.state.timeout_time.started);
                TEST_ASSERT_TRUE(x.state.timeout_time.previous == y.state.timeout_time.previous);
            }
            break;
        case BREEZE_INSPECT_STATE_COOLDOWN_TIME:
            EQ(x.state.cooldown_time.running, y.state.cooldown_time.running);
            EQ(x.state.cooldown_time.cooling, y.state.cooldown_time.cooling);
            if (x.state.cooldown_time.cooling)
                TEST_ASSERT_TRUE(x.state.cooldown_time.started == y.state.cooldown_time.started);
            if (x.state.cooldown_time.running || x.state.cooldown_time.cooling)
                TEST_ASSERT_TRUE(x.state.cooldown_time.previous == y.state.cooldown_time.previous);
            break;
        }
    }
}

typedef struct {
    breeze_trace_event_t events[512];
    size_t count;
    bool overflow;
} history_t;

static void record(const breeze_instance_t* instance, const breeze_trace_event_t* event, void* context)
{
    (void)instance;
    history_t* h = context;
    if (h->count == sizeof(h->events)/sizeof(h->events[0])) {
        h->overflow = true;
        return;
    }
    h->events[h->count++] = *event;
}

static void compare_history(history_t* a, history_t* b)
{
    TEST_ASSERT_FALSE(a->overflow || b->overflow);
    EQ(a->count, b->count);
    for (size_t i = 0; i < a->count; ++i) {
        const breeze_trace_event_t* x = &a->events[i];
        const breeze_trace_event_t* y = &b->events[i];
        EQ(x->kind, y->kind); EQ(x->index, y->index);
        if (x->kind == BREEZE_TRACE_NODE_RESULT || x->kind == BREEZE_TRACE_TICK_END) {
            EQ(x->error, y->error);
            if (x->error == BREEZE_ERROR_NONE) EQ(x->status, y->status);
        }
        if (x->kind == BREEZE_TRACE_ACTION_EXIT) EQ(x->reason, y->reason);
    }
    a->count = b->count = 0;
}

static void compare_guard(const guard_t* a, const guard_t* b)
{
    EQ(a->chance_draws, b->chance_draws); EQ(a->wait_draws, b->wait_draws);
    EQ(a->remembered, b->remembered);
    TEST_ASSERT_FALSE(a->lifecycle_error || b->lifecycle_error);
    for (size_t i = 0; i < ACTION_COUNT; ++i) {
        EQ(a->enters[i], b->enters[i]); EQ(a->ticks[i], b->ticks[i]);
        EQ(a->exits[i], b->exits[i]); EQ(a->aborts[i], b->aborts[i]); EQ(a->active[i], b->active[i]);
    }
}

static breeze_tree_t* trees[2];
static breeze_instance_t* instances[2];
static history_t histories[2];
static guard_t guard_contexts[2];

void setUp(void)
{
    memset(trees, 0, sizeof(trees));
    memset(instances, 0, sizeof(instances));
    memset(histories, 0, sizeof(histories));
}

void tearDown(void)
{
    for (size_t i = 0; i < 2; ++i) {
        if (instances[i]) {
            breeze_instance_set_trace(instances[i], NULL, NULL);
            breeze_instance_destroy(instances[i]);
        }
        breeze_tree_destroy(trees[i]);
    }
}

static void start_pair(void* a, void* b)
{
    compare_definitions(trees[0], trees[1]);
    instances[0] = breeze_instance_create(trees[0], a);
    instances[1] = breeze_instance_create(trees[1], b);
    TEST_ASSERT_NOT_NULL(instances[0]); TEST_ASSERT_NOT_NULL(instances[1]);
    if (breeze_trace_supported()) {
        for (size_t i = 0; i < 2; ++i)
            OK(breeze_instance_set_trace(instances[i], record, &histories[i]));
    }
    compare_states(instances[0], instances[1]);
}

static void compare_tick(breeze_error_t expected)
{
    breeze_status_t a = BREEZE_SUCCESS, b = BREEZE_SUCCESS;
    EQ(expected, breeze_tick(instances[0], &a));
    EQ(expected, breeze_tick(instances[1], &b));
    EQ(a, b);
    if (expected != BREEZE_ERROR_NONE) EQ(a, BREEZE_SUCCESS);
    if (breeze_trace_supported()) TEST_ASSERT_TRUE(histories[0].count > 0);
    compare_history(&histories[0], &histories[1]);
    compare_states(instances[0], instances[1]);
}

static void compare_abort(void)
{
    OK(breeze_instance_abort(instances[0])); OK(breeze_instance_abort(instances[1]));
    compare_history(&histories[0], &histories[1]);
    compare_states(instances[0], instances[1]);
}

static void guard_scenario(uint32_t chance, uint32_t wait)
{
    trees[0] = create_tree(true);
    trees[1] = modular_guard();
    TEST_ASSERT_NOT_NULL(trees[0]);
    guard_t* g = guard_contexts;
    g[0] = g[1] = (guard_t){.chance_sample = chance, .wait_sample = wait};
    start_pair(&g[0], &g[1]);
    const double times[] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,13.5,14,15,16,17,17.5};
    for (size_t i = 0; i < sizeof(times)/sizeof(times[0]); ++i) {
        for (size_t j = 0; j < 2; ++j) {
            g[j].time = times[i]; g[j].critical = i == 11 || i == 12;
            g[j].visible = (i >= 8 && i <= 11) || i == 14 || i == 15 || i >= 17;
            g[j].blocked = i < 5; g[j].animation_done = i == 9 || i == 18;
            if (i == 12) g[j].remembered = true;
        }
        if (i == 19) compare_abort();
        compare_tick(BREEZE_ERROR_NONE);
        compare_guard(&g[0], &g[1]);
    }
    compare_abort(); compare_guard(&g[0], &g[1]);
    TEST_ASSERT_TRUE(g[0].aborts[RETREAT] > 0);
    TEST_ASSERT_TRUE(g[0].wait_draws > 0);
    for (size_t i = 0; i < ACTION_COUNT; ++i) EQ(g[0].enters[i], g[0].exits[i]);
    if (chance == 0) TEST_ASSERT_TRUE(g[0].ticks[SPECIAL_DONE] > 0);
    else EQ(g[0].ticks[SPECIAL_START], 0);
    /* Compare destruction events too. */
    for (size_t i = 0; i < 2; ++i) {
        breeze_instance_destroy(instances[i]); instances[i] = NULL;
    }
    compare_history(&histories[0], &histories[1]);
}

static void test_guard_special(void) { guard_scenario(0, UINT32_C(0x80000000)); }
static void test_guard_normal(void) { guard_scenario(UINT32_MAX, UINT32_C(0xc0000000)); }

/* A second fixture repeatedly composes a timed, stateful subtree under a
 * Parallel. Application callbacks record the exact order, including exits. */
typedef struct {
    double time;
    bool invalid;
    unsigned events[256];
    size_t count;
} workload_t;

static workload_t workloads[2];

static void log_event(workload_t* w, unsigned event)
{
    TEST_ASSERT_TRUE(w->count < sizeof(w->events)/sizeof(w->events[0]));
    w->events[w->count++] = event;
}

static double workload_clock(void* context, const void* parameters)
{
    (void)parameters;
    workload_t* w = context;
    log_event(w, 1);
    return w->time;
}

static void work_enter(void* context, const void* parameters, void* state)
{
    log_event(context, 10 + *(const unsigned*)parameters);
    *(unsigned*)state = 0;
}

static breeze_status_t work_tick(void* context, const void* parameters, void* state)
{
    workload_t* w = context;
    log_event(w, 20 + *(const unsigned*)parameters);
    if (w->invalid) return (breeze_status_t)99;
    return ++*(unsigned*)state == 2 ? BREEZE_SUCCESS : BREEZE_RUNNING;
}

static void work_exit(void* context, const void* parameters, void* state, breeze_exit_reason_t reason)
{
    (void)state;
    log_event(context, 30 + 4 * *(const unsigned*)parameters + (unsigned)reason);
}

static void work_branch(breeze_builder_t* b)
{
    unsigned value = 7;
    const breeze_action_desc_t desc = {
        .enter = work_enter, .tick = work_tick, .exit = work_exit, .parameters = &value,
        .state_size = sizeof(unsigned), .state_alignment = _Alignof(unsigned),
    };
    TEST_ASSERT_TRUE(breeze_builder_cooldown_time(b, 2.0, workload_clock, NULL));
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(b, "Cooldown"));
    TEST_ASSERT_TRUE(breeze_builder_set_node_id(b, 42));
    TEST_ASSERT_TRUE(breeze_builder_timeout_time(b, 1.0, workload_clock, NULL));
    TEST_ASSERT_TRUE(breeze_builder_repeat(b, 2));
    TEST_ASSERT_TRUE(breeze_builder_timeout(b, 3));
    TEST_ASSERT_TRUE(breeze_builder_action_copy(b, &desc, sizeof(value)));
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(b, "Work"));
    TEST_ASSERT_TRUE(breeze_builder_end(b));
    TEST_ASSERT_TRUE(breeze_builder_end(b));
    TEST_ASSERT_TRUE(breeze_builder_end(b));
    TEST_ASSERT_TRUE(breeze_builder_end(b));
}

static breeze_tree_t* repeated_tree(bool modular)
{
    breeze_builder_t* b = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(b);
    breeze_tree_t* source = NULL;
    if (modular) {
        work_branch(b);
        source = breeze_builder_build(b);
        TEST_ASSERT_NOT_NULL(source);
        breeze_builder_reset(b);
    }
    TEST_ASSERT_TRUE(breeze_builder_parallel(b, BREEZE_PARALLEL_ALL));
    for (size_t i = 0; i < 2; ++i) {
        if (modular) TEST_ASSERT_TRUE(breeze_builder_append_tree(b, source));
        else work_branch(b);
    }
    breeze_tree_destroy(source);
    TEST_ASSERT_TRUE(breeze_builder_end(b));
    breeze_tree_t* result = breeze_builder_build(b);
    TEST_ASSERT_NOT_NULL(result);
    breeze_builder_destroy(b);
    return result;
}

static void compare_workload(void)
{
    EQ(workloads[0].count, workloads[1].count);
    for (size_t i = 0; i < workloads[0].count; ++i)
        EQ(workloads[0].events[i], workloads[1].events[i]);
    workloads[0].count = workloads[1].count = 0;
}

static void test_repeated_timed_parallel(void)
{
    trees[0] = repeated_tree(false);
    trees[1] = repeated_tree(true);
    memset(workloads, 0, sizeof(workloads));
    start_pair(&workloads[0], &workloads[1]);
    const double times[] = {0, .1, .2, .3, .4, 2.3, 2.4, 3.4, 4, 4.1, 4.2, 4.3, 4.4, 7};
    for (size_t i = 0; i < sizeof(times)/sizeof(times[0]); ++i) {
        workloads[0].time = workloads[1].time = times[i];
        if (i == 8) { compare_abort(); compare_workload(); }
        workloads[0].invalid = workloads[1].invalid = i == 9;
        compare_tick(i == 9 ? BREEZE_ERROR_INVALID_STATUS : BREEZE_ERROR_NONE);
        compare_workload();
        if (i == 3) {
            breeze_node_state_info_t state;
            OK(breeze_instance_inspect_node(instances[0], 1, &state));
            TEST_ASSERT_TRUE(state.state.cooldown_time.cooling);
            OK(breeze_instance_inspect_node(instances[0], 6, &state));
            TEST_ASSERT_TRUE(state.state.cooldown_time.cooling);
        }
    }
    compare_abort(); compare_workload();
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_guard_special);
    RUN_TEST(test_guard_normal);
    RUN_TEST(test_repeated_timed_parallel);
    return UNITY_END();
}
