// SPDX-License-Identifier: MIT
#include "breeze.h"
#include "unity.h"

typedef struct {
    char id;
    unsigned duration;
    breeze_status_t terminal;
} action_config_t;

typedef struct {
    char trace[256];
    size_t length;
    bool gate;
    breeze_instance_t* instance;
} fixture_t;

static fixture_t a, b;
static breeze_builder_t* builder;
static breeze_tree_t* tree;
static const action_config_t success = {'a', 1, BREEZE_SUCCESS};
static const action_config_t failure = {'b', 1, BREEZE_FAILURE};
static const action_config_t running_success = {'c', 2, BREEZE_SUCCESS};
static const action_config_t running_failure = {'d', 2, BREEZE_FAILURE};
static const action_config_t long_running = {'l', 4, BREEZE_SUCCESS};
static const action_config_t invalid = {'e', 2, (breeze_status_t)99};

static void record(fixture_t* f, char id, char event)
{
    TEST_ASSERT_TRUE(f->length + 2 < sizeof(f->trace));
    f->trace[f->length++] = id;
    f->trace[f->length++] = event;
    f->trace[f->length] = '\0';
}

static void enter(void* context, const void* parameters, void* state)
{
    const action_config_t* config = parameters;
    *(unsigned*)state = 0;
    record(context, config->id, 'E');
}

static breeze_status_t tick(void* context, const void* parameters, void* state)
{
    const action_config_t* config = parameters;
    unsigned* count = state;
    record(context, config->id, 'T');
    return ++*count >= config->duration ? config->terminal : BREEZE_RUNNING;
}

static void exit_action(void* context, const void* parameters, void* state,
                        breeze_exit_reason_t reason)
{
    (void)state;
    const action_config_t* config = parameters;
    record(context, config->id, reason == BREEZE_EXIT_SUCCESS ? 'S' :
        reason == BREEZE_EXIT_FAILURE ? 'F' : 'A');
}

static bool gate(void* context, const void* parameters)
{
    (void)parameters;
    fixture_t* f = context;
    record(f, 'g', 'T');
    return f->gate;
}

void setUp(void)
{
    a = (fixture_t){.gate = true};
    b = a;
    tree = NULL;
    builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
}

void tearDown(void)
{
    breeze_instance_destroy(a.instance);
    breeze_instance_destroy(b.instance);
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
}

static void action(const action_config_t* config)
{
    const breeze_action_desc_t desc = {
        .enter = enter, .tick = tick, .exit = exit_action,
        .parameters = config,
        .state_size = sizeof(unsigned), .state_alignment = _Alignof(unsigned),
    };
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
}

static void sequence(void)
{
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_REACTIVE));
}

static void selector(void)
{
    TEST_ASSERT_TRUE(breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE));
}

static void end(void)
{
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
}

static void build(void)
{
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    a.instance = breeze_instance_create(tree, &a);
    TEST_ASSERT_NOT_NULL(a.instance);
}

static void expect_tick(fixture_t* f, breeze_status_t expected)
{
    breeze_status_t status;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(f->instance, &status));
    TEST_ASSERT_EQUAL_INT(expected, status);
}

static void parallel(breeze_parallel_policy_t policy)
{
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, policy));
}

static void test_all_cache_and_restart(void)
{
    parallel(BREEZE_PARALLEL_ALL); action(&success); action(&running_success); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_STRING("aEaTaScEcTcTcS", a.trace);
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("aEaTaScEcTcTcSaEaTaScEcT", a.trace);
}

static void test_any_cache_and_restart(void)
{
    parallel(BREEZE_PARALLEL_ANY); action(&failure); action(&running_failure); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_STRING("bEbTbFdEdTdTdF", a.trace);
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("bEbTbFdEdTdTdFbEbTbFdEdT", a.trace);
}

static void test_all_failure_aborts_visited_and_unvisited(void)
{
    parallel(BREEZE_PARALLEL_ALL); action(&long_running); action(&running_failure);
    action(&running_success); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_STRING("lElTdEdTcEcTlTdTdFlAcA", a.trace);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(a.instance));
    TEST_ASSERT_EQUAL_STRING("lElTdEdTcEcTlTdTdFlAcA", a.trace);
}

static void test_any_success_aborts_visited_and_unvisited(void)
{
    parallel(BREEZE_PARALLEL_ANY); action(&long_running); action(&running_success);
    action(&running_failure); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_STRING("lElTcEcTdEdTlTcTcSlAdA", a.trace);
}

static void test_short_circuit_pending(void)
{
    parallel(BREEZE_PARALLEL_ANY); action(&success); action(&long_running); end(); build();
    expect_tick(&a, BREEZE_SUCCESS);
    expect_tick(&a, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_STRING("aEaTaSaEaTaS", a.trace);
}

static void test_explicit_abort_resets_cache(void)
{
    parallel(BREEZE_PARALLEL_ALL); action(&success); action(&long_running);
    action(&running_success); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(a.instance));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(a.instance));
    TEST_ASSERT_EQUAL_STRING("aEaTaSlElTcEcTlAcA", a.trace);
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("aEaTaSlElTcEcTlAcAaEaTaSlElTcEcT", a.trace);
}

static void test_nested_destroy(void)
{
    parallel(BREEZE_PARALLEL_ALL);
    parallel(BREEZE_PARALLEL_ALL); action(&long_running); action(&running_success); end();
    sequence(); action(&running_failure); end(); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    breeze_instance_destroy(a.instance); a.instance = NULL;
    TEST_ASSERT_EQUAL_STRING("lElTcEcTdEdTlAcAdA", a.trace);
}

static void test_error_aborts_all(void)
{
    parallel(BREEZE_PARALLEL_ALL); action(&long_running); action(&invalid);
    action(&running_success); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    breeze_status_t status = BREEZE_SUCCESS;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STATUS, breeze_tick(a.instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
    TEST_ASSERT_EQUAL_STRING("lElTeEeTcEcTlTeTlAeAcA", a.trace);
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("lElTeEeTcEcTlTeTlAeAcAlElTeEeTcEcT", a.trace);
}

static void test_reactive_displaces_parallel(void)
{
    selector(); TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    parallel(BREEZE_PARALLEL_ALL); action(&success); action(&long_running);
    action(&running_success); end(); end(); build();
    a.gate = false;
    expect_tick(&a, BREEZE_RUNNING);
    a.gate = true;
    expect_tick(&a, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_STRING("gTaEaTaSlElTcEcTgTlAcA", a.trace);
    a.gate = false;
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("gTaEaTaSlElTcEcTgTlAcAgTaEaTaSlElTcEcT", a.trace);
}

static void test_independent_instances(void)
{
    parallel(BREEZE_PARALLEL_ALL); action(&success); action(&running_success); end(); build();
    b.instance = breeze_instance_create(tree, &b);
    TEST_ASSERT_NOT_NULL(b.instance);
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&b, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_SUCCESS);
    expect_tick(&b, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_STRING("aEaTaScEcTcTcS", a.trace);
    TEST_ASSERT_EQUAL_STRING(a.trace, b.trace);
}

static void test_nested_decisive(void)
{
    parallel(BREEZE_PARALLEL_ANY);
    parallel(BREEZE_PARALLEL_ALL); action(&long_running); action(&running_success); end();
    action(&running_success); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_STRING("lElTcEcTcEcTlTcTcScTcSlA", a.trace);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_all_cache_and_restart);
    RUN_TEST(test_any_cache_and_restart);
    RUN_TEST(test_all_failure_aborts_visited_and_unvisited);
    RUN_TEST(test_any_success_aborts_visited_and_unvisited);
    RUN_TEST(test_short_circuit_pending);
    RUN_TEST(test_explicit_abort_resets_cache);
    RUN_TEST(test_nested_destroy);
    RUN_TEST(test_error_aborts_all);
    RUN_TEST(test_reactive_displaces_parallel);
    RUN_TEST(test_independent_instances);
    RUN_TEST(test_nested_decisive);
    return UNITY_END();
}
