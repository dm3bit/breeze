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

static void test_sequence_guard_abort(void)
{
    sequence();
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    action(&running_success); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    a.gate = false;
    expect_tick(&a, BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_STRING("gTcEcTgTcA", a.trace);
    a.gate = true;
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_STRING("gTcEcTgTcAgTcEcTgTcTcS", a.trace);
}

static void test_selector_running_replacement(void)
{
    selector(); sequence();
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    action(&running_success); end(); action(&long_running); end(); build();
    a.gate = false;
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_RUNNING);
    a.gate = true;
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("gTlElTgTlTgTcEcTlA", a.trace);
    expect_tick(&a, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_STRING("gTlElTgTlTgTcEcTlAgTcTcS", a.trace);
}

static void test_selector_terminal_replacement(void)
{
    selector(); TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    action(&long_running); end(); build();
    a.gate = false;
    expect_tick(&a, BREEZE_RUNNING);
    a.gate = true;
    expect_tick(&a, BREEZE_SUCCESS);
    expect_tick(&a, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_STRING("gTlElTgTlAgT", a.trace);
}

static void test_sequence_earlier_running_replacement(void)
{
    sequence(); selector();
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    action(&running_success); end(); action(&long_running); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    a.gate = false;
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("gTlElTgTcEcTlA", a.trace);
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("gTlElTgTcEcTlAgTcTcSlElT", a.trace);
}

static void test_previous_child_completes_then_later_runs(void)
{
    selector(); action(&failure); action(&running_failure);
    action(&running_success); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("bEbTbFdEdTbEbTbFdTdFcEcTbEbTbFdEdTcA", a.trace);
}

static void test_displaced_memory_subtree_resets(void)
{
    selector(); TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    action(&success); action(&long_running); end(); end(); build();
    a.gate = false;
    expect_tick(&a, BREEZE_RUNNING);
    a.gate = true;
    expect_tick(&a, BREEZE_SUCCESS);
    a.gate = false;
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("gTaEaTaSlElTgTlAgTaEaTaSlElT", a.trace);
}

static void test_memory_parent_reactive_child(void)
{
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    action(&success); sequence();
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    action(&long_running); end(); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    a.gate = false;
    expect_tick(&a, BREEZE_FAILURE);
    a.gate = true;
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("aEaTaSgTlElTgTlAaEaTaSgTlElT", a.trace);
}

static void test_error_while_previous_branch_active(void)
{
    selector(); sequence();
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    action(&invalid); end(); action(&long_running); end(); build();
    a.gate = false;
    expect_tick(&a, BREEZE_RUNNING);
    a.gate = true;
    expect_tick(&a, BREEZE_RUNNING);
    breeze_status_t status = BREEZE_SUCCESS;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STATUS, breeze_tick(a.instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
    TEST_ASSERT_EQUAL_STRING("gTlElTgTeEeTlAgTeTeA", a.trace);
    a.gate = false;
    expect_tick(&a, BREEZE_RUNNING);
}

static void test_abort_nested_inverter(void)
{
    sequence(); TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder)); action(&long_running); end(); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(a.instance));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(a.instance));
    expect_tick(&a, BREEZE_RUNNING);
    breeze_instance_destroy(a.instance); a.instance = NULL;
    TEST_ASSERT_EQUAL_STRING("gTlElTlAgTlElTlA", a.trace);
}

static void test_independent_instances(void)
{
    sequence(); TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    action(&running_success); end(); build();
    b.instance = breeze_instance_create(tree, &b);
    TEST_ASSERT_NOT_NULL(b.instance);
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&b, BREEZE_RUNNING);
    a.gate = false;
    expect_tick(&a, BREEZE_FAILURE);
    expect_tick(&b, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_STRING("gTcEcTgTcA", a.trace);
    TEST_ASSERT_EQUAL_STRING("gTcEcTgTcTcS", b.trace);
}

static void test_exhaustion(void)
{
    selector(); action(&running_failure); action(&failure); end(); build();
    expect_tick(&a, BREEZE_RUNNING);
    expect_tick(&a, BREEZE_FAILURE);
    expect_tick(&a, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_STRING("dEdTdTdFbEbTbFdEdT", a.trace);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_sequence_guard_abort);
    RUN_TEST(test_selector_running_replacement);
    RUN_TEST(test_selector_terminal_replacement);
    RUN_TEST(test_sequence_earlier_running_replacement);
    RUN_TEST(test_previous_child_completes_then_later_runs);
    RUN_TEST(test_displaced_memory_subtree_resets);
    RUN_TEST(test_memory_parent_reactive_child);
    RUN_TEST(test_error_while_previous_branch_active);
    RUN_TEST(test_abort_nested_inverter);
    RUN_TEST(test_independent_instances);
    RUN_TEST(test_exhaustion);
    return UNITY_END();
}
