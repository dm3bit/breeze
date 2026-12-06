// SPDX-License-Identifier: MIT
#include <breeze.h>
#include <breeze_std.h>
#include <stdio.h>
#include <stdlib.h>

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

static bool step(breeze_instance_t* instance, guard_t* g, double time,
                 bool critical_now, bool visible_now, bool blocked_now, bool animation_now,
                 breeze_status_t expected)
{
    g->time = time;
    g->critical = critical_now;
    g->visible = visible_now;
    g->blocked = blocked_now;
    g->animation_done = animation_now;
    breeze_status_t status;
    const breeze_error_t error = breeze_tick(instance, &status);
    if (error != BREEZE_ERROR_NONE) {
        fprintf(stderr, "%s: %s\n", g->name, breeze_error_string(error));
        return false;
    }
    printf("%4.1f %-5s status=%s path=%u patrol=%u special=%u/%u normal=%u search=%u\n",
        time, g->name, status == BREEZE_RUNNING ? "RUNNING" :
        status == BREEZE_SUCCESS ? "SUCCESS" : "FAILURE", g->ticks[PATH],
        g->ticks[PATROL_DONE], g->ticks[SPECIAL_START], g->ticks[SPECIAL_DONE],
        g->ticks[NORMAL], g->ticks[SEARCH]);
    if (status != expected) {
        fprintf(stderr, "%s at %.1f: expected status %d, got %d\n",
            g->name, time, (int)expected, (int)status);
        return false;
    }
    return !g->lifecycle_error;
}

int main(void)
{
    int result = EXIT_FAILURE;
    breeze_tree_t* tree = create_tree();
    guard_t a = {.name = "alpha", .chance_sample = 0, .wait_sample = UINT32_C(0x80000000)};
    guard_t b = {.name = "beta", .chance_sample = UINT32_MAX, .wait_sample = UINT32_C(0xc0000000)};
    breeze_instance_t* ia = NULL;
    breeze_instance_t* ib = NULL;
    CHECK(tree != NULL);
    ia = breeze_instance_create(tree, &a);
    ib = breeze_instance_create(tree, &b);
    CHECK(ia && ib);
    printf("Shared tree: %zu nodes, %zu state bytes per guard\n",
        breeze_tree_get_node_count(tree), breeze_tree_get_instance_memory_size(tree));
#define STEP(t, c, v, p, f, sa, sb) do { \
    CHECK(step(ia, &a, t, c, v, p, f, sa)); \
    CHECK(step(ib, &b, t, c, v, p, f, sb)); } while (0)
    STEP(0.0, false, false, true, false, BREEZE_RUNNING, BREEZE_RUNNING);
    STEP(1.0, false, false, true, false, BREEZE_RUNNING, BREEZE_RUNNING);
    STEP(2.0, false, false, true, false, BREEZE_RUNNING, BREEZE_RUNNING);
    CHECK(a.ticks[PATH] == 2 && b.ticks[PATH] == 2);
    CHECK(a.active[IDLE] && b.active[IDLE]);
    STEP(3.0, false, false, true, false, BREEZE_RUNNING, BREEZE_RUNNING);
    STEP(4.0, false, false, true, false, BREEZE_RUNNING, BREEZE_RUNNING);
    CHECK(a.aborts[IDLE] == 1 && b.aborts[IDLE] == 1);
    CHECK(a.ticks[MOVE] == 1 && b.ticks[MOVE] == 1);
    CHECK(a.wait_draws == 0 && b.wait_draws == 0);
    STEP(5.0, false, false, false, false, BREEZE_RUNNING, BREEZE_RUNNING);
    STEP(6.0, false, false, false, false, BREEZE_RUNNING, BREEZE_RUNNING);
    STEP(7.0, false, false, false, false, BREEZE_RUNNING, BREEZE_RUNNING);
    CHECK(a.wait_draws == 1 && b.wait_draws == 1);
    CHECK(a.ticks[PATROL_DONE] == 1 && b.ticks[PATROL_DONE] == 0);
    STEP(8.0, false, true, false, false, BREEZE_RUNNING, BREEZE_RUNNING);
    CHECK(a.ticks[SPECIAL_START] == 1 && a.ticks[SPECIAL_DONE] == 0);
    CHECK(b.ticks[SPECIAL_START] == 0 && b.ticks[NORMAL] == 1);
    STEP(9.0, false, true, false, true, BREEZE_SUCCESS, BREEZE_SUCCESS);
    CHECK(a.ticks[SPECIAL_DONE] == 1 && a.chance_draws == 1);
    CHECK(b.ticks[NORMAL] == 1); /* WaitTime completed without repeating the attack. */
    STEP(10.0, false, true, false, false, BREEZE_RUNNING, BREEZE_RUNNING);
    CHECK(a.ticks[NORMAL] == 1 && a.chance_draws == 1);
    STEP(11.0, true, true, false, false, BREEZE_RUNNING, BREEZE_RUNNING);
    CHECK(a.active[RETREAT] && b.active[RETREAT]);
    a.remembered = b.remembered = true;
    STEP(12.0, true, false, false, false, BREEZE_RUNNING, BREEZE_RUNNING);
    CHECK(a.aborts[RETREAT] == 1 && b.aborts[RETREAT] == 1);
    CHECK(a.ticks[RETREAT] == 1 && b.ticks[RETREAT] == 1);
    STEP(13.0, false, false, false, false, BREEZE_RUNNING, BREEZE_RUNNING);
    CHECK(a.ticks[SEARCH] == 2 && b.ticks[SEARCH] == 2);
    STEP(13.5, false, true, false, false, BREEZE_RUNNING, BREEZE_RUNNING);
    CHECK(a.chance_draws == 1 && a.ticks[SPECIAL_START] == 1);
    STEP(14.0, false, true, false, false, BREEZE_RUNNING, BREEZE_SUCCESS);
    CHECK(a.chance_draws == 2 && a.ticks[SPECIAL_START] == 2);
    CHECK(a.ticks[SPECIAL_DONE] == 1 && b.ticks[SPECIAL_START] == 0);
    STEP(15.0, false, false, false, false, BREEZE_SUCCESS, BREEZE_SUCCESS);
    CHECK(!a.remembered && !b.remembered);
    CHECK(a.ticks[SEARCH] == 3 && b.ticks[SEARCH] == 3);
    STEP(16.0, false, true, false, false, BREEZE_RUNNING, BREEZE_RUNNING);
    CHECK(a.ticks[SPECIAL_START] == 3 && a.ticks[SPECIAL_DONE] == 1);
    STEP(17.0, false, true, false, true, BREEZE_SUCCESS, BREEZE_SUCCESS);
    CHECK(a.ticks[SPECIAL_DONE] == 2);
    CHECK(breeze_instance_abort(ia) == BREEZE_ERROR_NONE);
    STEP(17.5, false, true, false, false, BREEZE_RUNNING, BREEZE_RUNNING);
    CHECK(a.ticks[SPECIAL_START] == 4 && a.ticks[SPECIAL_DONE] == 2);
    CHECK(b.ticks[SPECIAL_START] == 0);
    CHECK(breeze_instance_abort(ia) == BREEZE_ERROR_NONE);
    CHECK(breeze_instance_abort(ib) == BREEZE_ERROR_NONE);
    for (size_t i = 0; i < ACTION_COUNT; ++i) {
        CHECK(!a.active[i] && !b.active[i]);
        CHECK(a.enters[i] == a.exits[i] && b.enters[i] == b.exits[i]);
    }
    CHECK(!a.lifecycle_error && !b.lifecycle_error);
    result = EXIT_SUCCESS;
cleanup:
    breeze_instance_destroy(ia);
    breeze_instance_destroy(ib);
    breeze_tree_destroy(tree);
    if (result == EXIT_SUCCESS) puts("Advanced guard scenario passed");
    return result;
}
