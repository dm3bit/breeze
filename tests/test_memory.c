// SPDX-License-Identifier: MIT
#include "breeze.h"
#include "unity.h"
#include <string.h>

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
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
}

static void selector(void)
{
    TEST_ASSERT_TRUE(breeze_builder_selector(builder, BREEZE_COMPOSITE_MEMORY));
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

static void test_sequence_resume_and_restart(void)
{
    sequence(); action(&success); action(&running_success); action(&success); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("aEaTaScEcT", a.trace);
    expect_tick(&a, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_STRING("aEaTaScEcTcTcSaEaTaS", a.trace);
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("aEaTaScEcTcTcSaEaTaSaEaTaScEcT", a.trace);
}

static void test_sequence_failure_short_circuit(void)
{
    sequence(); action(&success); action(&running_failure); action(&success); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_STRING("aEaTaSdEdTdTdF", a.trace);
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("aEaTaSdEdTdTdFaEaTaSdEdT", a.trace);
}

static void test_selector_resume_and_restart(void)
{
    selector(); action(&failure); action(&running_failure); action(&success); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_STRING("bEbTbFdEdTdTdFaEaTaS", a.trace);
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("bEbTbFdEdTdTdFaEaTaSbEbTbFdEdT", a.trace);
}

static void test_selector_success_short_circuit(void)
{
    selector(); action(&failure); action(&running_success); action(&failure); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_STRING("bEbTbFcEcTcTcS", a.trace);
}

static void test_all_terminal(void)
{
    selector(); action(&failure); action(&failure); end(); build();
    expect_tick(&a, BREEZE_FAILURE);
    expect_tick(&a, BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_STRING("bEbTbFbEbTbFbEbTbFbEbTbF", a.trace);
}

static void test_nested_abort_and_restart(void)
{
    sequence(); action(&success);
    selector(); action(&failure);
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder)); action(&running_failure); end();
    end(); action(&success); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(a.instance));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(a.instance));
    TEST_ASSERT_EQUAL_STRING("aEaTaSbEbTbFdEdTdA", a.trace);
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_STRING("aEaTaSbEbTbFdEdTdAaEaTaSbEbTbFdEdTdTdFaEaTaS", a.trace);
}

static void test_memory_skips_changed_condition(void)
{
    sequence(); TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    action(&running_success); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    a.gate = false;
    expect_tick(&a, BREEZE_SUCCESS);
    expect_tick(&a, BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_STRING("gTcEcTcTcSgT", a.trace);
}

static void test_independent_cursors(void)
{
    sequence(); action(&success); action(&running_success); end(); build();
    b.instance = breeze_instance_create(tree, &b);
    TEST_ASSERT_NOT_NULL(b.instance);
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&b, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(a.instance));
    expect_tick(&b, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_STRING("aEaTaScEcTcTcS", a.trace);
    TEST_ASSERT_EQUAL_STRING(a.trace, b.trace);
}

static void test_error_resets_nested_progress(void)
{
    sequence(); action(&success); sequence(); action(&invalid); end(); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    breeze_status_t status = BREEZE_SUCCESS;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STATUS, breeze_tick(a.instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
    TEST_ASSERT_EQUAL_STRING("aEaTaSeEeTeTeA", a.trace);
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("aEaTaSeEeTeTeAaEaTaSeEeT", a.trace);
}

static void test_destroy_nested_running(void)
{
    selector(); action(&failure); sequence(); action(&running_success); end(); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    breeze_instance_destroy(a.instance);
    a.instance = NULL;
    TEST_ASSERT_EQUAL_STRING("bEbTbFcEcTcA", a.trace);
}

static void test_unsupported_parallel_after_success(void)
{
    sequence(); action(&success);
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
    action(&success); end(); end(); build();
    breeze_status_t status = BREEZE_RUNNING;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_UNSUPPORTED_NODE, breeze_tick(a.instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
    TEST_ASSERT_EQUAL_STRING("aEaTaS", a.trace);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_sequence_resume_and_restart);
    RUN_TEST(test_sequence_failure_short_circuit);
    RUN_TEST(test_selector_resume_and_restart);
    RUN_TEST(test_selector_success_short_circuit);
    RUN_TEST(test_all_terminal);
    RUN_TEST(test_nested_abort_and_restart);
    RUN_TEST(test_memory_skips_changed_condition);
    RUN_TEST(test_independent_cursors);
    RUN_TEST(test_error_resets_nested_progress);
    RUN_TEST(test_destroy_nested_running);
    RUN_TEST(test_unsupported_parallel_after_success);
    return UNITY_END();
}
