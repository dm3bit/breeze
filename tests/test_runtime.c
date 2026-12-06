// SPDX-License-Identifier: MIT
#include "unity.h"
#include "breeze.h"
#include <string.h>

typedef struct {
    char trace[64];
    size_t length;
    unsigned ticks;
    unsigned duration;
    breeze_status_t terminal;
    bool predicate;
    bool reenter;
    breeze_instance_t* instance;
} fixture_t;

static fixture_t a;
static fixture_t b;
static breeze_builder_t* builder;
static breeze_tree_t* tree;
static const unsigned parameter = 42;

static void record(fixture_t* f, char event)
{
    TEST_ASSERT_TRUE(f->length + 1 < sizeof(f->trace));
    f->trace[f->length++] = event;
    f->trace[f->length] = '\0';
}

static void expect_trace(const fixture_t* f, const char* expected)
{
    TEST_ASSERT_TRUE(strcmp(f->trace, expected) == 0);
}

static void enter(void* context, const void* parameters, void* state)
{
    fixture_t* f = context;
    TEST_ASSERT_TRUE(parameters == &parameter);
    TEST_ASSERT_NOT_NULL(state);
    *(unsigned*)state = 0;
    record(f, 'E');
}

static void check_busy(fixture_t* f)
{
    breeze_status_t status = BREEZE_FAILURE;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_BUSY, breeze_tick(f->instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_FAILURE, status);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_BUSY, breeze_instance_abort(f->instance));
    breeze_instance_destroy(f->instance);
}

static breeze_status_t tick(void* context, const void* parameters, void* state)
{
    fixture_t* f = context;
    TEST_ASSERT_TRUE(parameters == &parameter);
    unsigned* progress = state;
    ++*progress;
    ++f->ticks;
    record(f, 'T');
    if (f->reenter) {
        check_busy(f);
    }
    return *progress >= f->duration ? f->terminal : BREEZE_RUNNING;
}

static void exit_action(void* context, const void* parameters, void* state,
                        breeze_exit_reason_t reason)
{
    fixture_t* f = context;
    TEST_ASSERT_TRUE(parameters == &parameter);
    TEST_ASSERT_NOT_NULL(state);
    TEST_ASSERT_TRUE(*(unsigned*)state > 0);
    switch (reason) {
        case BREEZE_EXIT_SUCCESS: record(f, 'S'); break;
        case BREEZE_EXIT_FAILURE: record(f, 'F'); break;
        case BREEZE_EXIT_ABORTED: record(f, 'A'); break;
    }
    if (f->reenter) {
        check_busy(f);
    }
}

static bool condition(void* context, const void* parameters)
{
    fixture_t* f = context;
    TEST_ASSERT_TRUE(parameters == &parameter);
    record(f, 'C');
    return f->predicate;
}

static breeze_status_t stateless_tick(void* context, const void* parameters, void* state)
{
    TEST_ASSERT_NULL(parameters);
    TEST_ASSERT_NULL(state);
    fixture_t* f = context;
    record(f, 'T');
    return f->terminal;
}

void setUp(void)
{
    a = (fixture_t){.duration = 1, .terminal = BREEZE_SUCCESS};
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

static void append_action(void)
{
    const breeze_action_desc_t desc = {
        .enter = enter, .tick = tick, .exit = exit_action,
        .parameters = &parameter,
        .state_size = sizeof(unsigned), .state_alignment = _Alignof(unsigned),
    };
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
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
    breeze_status_t status = BREEZE_RUNNING;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(f->instance, &status));
    TEST_ASSERT_EQUAL_INT(expected, status);
}

static void test_immediate_success_and_restart(void)
{
    append_action(); build();
    expect_tick(&a, BREEZE_SUCCESS);
    expect_tick(&a, BREEZE_SUCCESS);
    expect_trace(&a, "ETSETS");
}

static void test_immediate_failure_and_restart(void)
{
    a.terminal = BREEZE_FAILURE;
    append_action(); build();
    expect_tick(&a, BREEZE_FAILURE);
    expect_tick(&a, BREEZE_FAILURE);
    expect_trace(&a, "ETFETF");
}

static void test_running_resume(void)
{
    a.duration = 3;
    append_action(); build();
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_RUNNING);
    expect_trace(&a, "ETT");
    expect_tick(&a, BREEZE_SUCCESS);
    expect_trace(&a, "ETTTS");
    expect_tick(&a, BREEZE_RUNNING);
    expect_trace(&a, "ETTTSET");
}

static void test_abort_and_restart(void)
{
    a.duration = 2;
    append_action(); build();
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(a.instance));
    expect_trace(&a, "");
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(a.instance));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(a.instance));
    expect_trace(&a, "ETA");
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(a.instance));
    expect_trace(&a, "ETAETTS");
}

static void test_destroy_running(void)
{
    a.duration = 2;
    append_action(); build();
    expect_tick(&a, BREEZE_RUNNING);
    breeze_instance_destroy(a.instance);
    a.instance = NULL;
    expect_trace(&a, "ETA");
}

static void test_condition(void)
{
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, &parameter));
    build();
    expect_tick(&a, BREEZE_FAILURE);
    a.predicate = true;
    expect_tick(&a, BREEZE_SUCCESS);
    expect_trace(&a, "CC");
}

static void test_inverter_lifecycle(void)
{
    a.duration = 2;
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    append_action();
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_FAILURE);
    a.terminal = BREEZE_FAILURE;
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_SUCCESS);
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(a.instance));
    expect_trace(&a, "ETTSETTFETA");
}

static void test_nested_inverter(void)
{
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, &parameter));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    expect_tick(&a, BREEZE_FAILURE);
    a.predicate = true;
    expect_tick(&a, BREEZE_SUCCESS);
}

static void test_shared_definition(void)
{
    a.duration = 2;
    b.duration = 3;
    append_action(); build();
    b.instance = breeze_instance_create(tree, &b);
    TEST_ASSERT_NOT_NULL(b.instance);
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&b, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_SUCCESS);
    expect_tick(&b, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(a.instance));
    expect_tick(&b, BREEZE_SUCCESS);
    expect_trace(&a, "ETTS");
    expect_trace(&b, "ETTTS");
}

static void test_optional_callbacks(void)
{
    const breeze_action_desc_t desc = {.tick = stateless_tick};
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    build();
    a.terminal = BREEZE_RUNNING;
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(a.instance));
    a.terminal = BREEZE_SUCCESS;
    expect_tick(&a, BREEZE_SUCCESS);
    expect_trace(&a, "TT");
}

static void test_invalid_status_cleanup(void)
{
    a.duration = 2;
    a.terminal = (breeze_status_t)99;
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    append_action();
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    expect_tick(&a, BREEZE_RUNNING);
    breeze_status_t status = BREEZE_SUCCESS;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STATUS, breeze_tick(a.instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
    expect_trace(&a, "ETTA");
    a.terminal = BREEZE_SUCCESS;
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_FAILURE);
    expect_trace(&a, "ETTAETTS");
}

static void test_reentrant_operations(void)
{
    a.reenter = true;
    a.duration = 2;
    append_action(); build();
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(a.instance));
    expect_trace(&a, "ETA");
    expect_tick(&a, BREEZE_RUNNING);
    breeze_instance_destroy(a.instance);
    a.instance = NULL;
    expect_trace(&a, "ETAETA");
}

static void test_null_arguments(void)
{
    append_action(); build();
    breeze_status_t status = BREEZE_SUCCESS;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_tick(NULL, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_tick(a.instance, NULL));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_instance_abort(NULL));
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
    expect_trace(&a, "");
}

static void test_unsupported_composite(void)
{
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_REACTIVE));
    append_action();
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    breeze_status_t status = BREEZE_RUNNING;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_UNSUPPORTED_NODE, breeze_tick(a.instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
    expect_trace(&a, "");
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_immediate_success_and_restart);
    RUN_TEST(test_immediate_failure_and_restart);
    RUN_TEST(test_running_resume);
    RUN_TEST(test_abort_and_restart);
    RUN_TEST(test_destroy_running);
    RUN_TEST(test_condition);
    RUN_TEST(test_inverter_lifecycle);
    RUN_TEST(test_nested_inverter);
    RUN_TEST(test_shared_definition);
    RUN_TEST(test_optional_callbacks);
    RUN_TEST(test_invalid_status_cleanup);
    RUN_TEST(test_reentrant_operations);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_unsupported_composite);
    return UNITY_END();
}
