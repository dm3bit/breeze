// SPDX-License-Identifier: MIT
#include "advanced_guard_model.h"

/* CHECK is deliberately enabled in Release builds as well. */
#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #expr); \
    goto cleanup; } } while (0)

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
    breeze_tree_t* tree = create_tree(false);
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
