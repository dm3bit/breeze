// SPDX-License-Identifier: MIT
#include "unity.h"
#include "instance.h"

static breeze_builder_t* builder;
static breeze_tree_t* tree;
static breeze_instance_t* first;
static breeze_instance_t* second;
static unsigned calls;

static bool condition(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    ++calls;
    return true;
}

static void enter(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    ++calls;
}

static breeze_status_t tick(void* context, const void* parameters, void* state)
{
    enter(context, parameters, state);
    return BREEZE_SUCCESS;
}

static void exit_action(void* context, const void* parameters, void* state,
                        breeze_exit_reason_t reason)
{
    (void)reason;
    enter(context, parameters, state);
}

void setUp(void)
{
    builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    tree = NULL;
    first = NULL;
    second = NULL;
    calls = 0;
}

void tearDown(void)
{
    breeze_instance_destroy(first);
    breeze_instance_destroy(second);
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
}

static void build(void)
{
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
}

static void build_mixed(void)
{
    const breeze_action_desc_t desc = {
        .enter = enter, .tick = tick, .exit = exit_action,
        .state_size = sizeof(max_align_t),
        .state_alignment = _Alignof(max_align_t),
    };
    const breeze_action_desc_t plain = { .tick = tick };
    TEST_ASSERT_TRUE(breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &plain));
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
}

static void test_null_arguments(void)
{
    TEST_ASSERT_NULL(breeze_instance_create(NULL, NULL));
    TEST_ASSERT_NULL(breeze_instance_get_tree(NULL));
    TEST_ASSERT_NULL(breeze_instance_get_context(NULL));
    breeze_instance_destroy(NULL);
}

static void test_stateless_instance(void)
{
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    first = breeze_instance_create(tree, NULL);
    TEST_ASSERT_NOT_NULL(first);
    TEST_ASSERT_NULL(first->memory);
    TEST_ASSERT_NULL(breeze_instance_state(first, tree->nodes[0].state_offset));
    TEST_ASSERT_NULL(breeze_instance_state(first, tree->nodes[1].state_offset));
    TEST_ASSERT_TRUE(breeze_instance_get_tree(first) == tree);
    TEST_ASSERT_NULL(breeze_instance_get_context(first));
    TEST_ASSERT_EQUAL_UINT32(0u, calls);
}

static void test_initial_state(void)
{
    build_mixed();
    first = breeze_instance_create(tree, NULL);
    TEST_ASSERT_NOT_NULL(first);
    for (size_t i = 0; i < tree->node_count; ++i) {
        const breeze_node_t* node = &tree->nodes[i];
        void* state = breeze_instance_state(first, node->state_offset);
        switch (node->type) {
            case BREEZE_NODE_ACTION:
                TEST_ASSERT_FALSE(((breeze_action_state_t*)state)->active);
                break;
            case BREEZE_NODE_SEQUENCE:
            case BREEZE_NODE_SELECTOR:
                TEST_ASSERT_EQUAL_UINT32(BREEZE_INVALID_NODE_INDEX,
                    ((breeze_composite_state_t*)state)->running_child);
                break;
            case BREEZE_NODE_PARALLEL:
                for (size_t j = 0; j < node->data.parallel.child_count; ++j) {
                    TEST_ASSERT_EQUAL_INT(BREEZE_PARALLEL_CHILD_PENDING,
                        ((breeze_parallel_child_state_t*)state)[j]);
                }
                break;
            case BREEZE_NODE_RANDOM_SELECTOR:
            case BREEZE_NODE_WEIGHTED_SELECTOR:
            case BREEZE_NODE_UTILITY_SELECTOR:
            case BREEZE_NODE_REPEAT:
            case BREEZE_NODE_RETRY:
            case BREEZE_NODE_TIMEOUT:
            case BREEZE_NODE_TIMEOUT_TIME:
            case BREEZE_NODE_COOLDOWN:
            case BREEZE_NODE_COOLDOWN_TIME:
            case BREEZE_NODE_SUCCEEDER:
            case BREEZE_NODE_FAILER:
                TEST_ASSERT_TRUE(false); /* Not present in this fixture. */
                break;
            case BREEZE_NODE_REPEAT_FOREVER:
            case BREEZE_NODE_REPEAT_UNTIL_FAILURE:
            case BREEZE_NODE_RETRY_UNTIL_SUCCESS:
            case BREEZE_NODE_CONDITION:
            case BREEZE_NODE_INVERTER:
                TEST_ASSERT_NULL(state);
                break;
        }
    }
    TEST_ASSERT_EQUAL_UINT32(0u, calls);
}

static void test_alignment_and_inline_storage(void)
{
    build_mixed();
    first = breeze_instance_create(tree, NULL);
    TEST_ASSERT_NOT_NULL(first);
    const size_t alignment = tree->instance_memory_alignment;
    const size_t remainder = sizeof(*first) % alignment;
    const size_t offset = sizeof(*first) + (remainder ? alignment - remainder : 0);
    TEST_ASSERT_TRUE(first->memory == (unsigned char*)first + offset);
    TEST_ASSERT_TRUE((uintptr_t)first->memory % alignment == 0);
    for (size_t i = 0; i < tree->node_count; ++i) {
        const breeze_node_t* node = &tree->nodes[i];
        void* state = breeze_instance_state(first, node->state_offset);
        switch (node->type) {
            case BREEZE_NODE_ACTION: {
                TEST_ASSERT_TRUE((uintptr_t)state % _Alignof(breeze_action_state_t) == 0);
                void* user = breeze_instance_state(first, node->data.action.user_state_offset);
                if (node->data.action.desc.state_size) {
                    TEST_ASSERT_NOT_NULL(user);
                    TEST_ASSERT_TRUE((uintptr_t)user % node->data.action.desc.state_alignment == 0);
                    *(max_align_t*)user = (max_align_t){0};
                } else {
                    TEST_ASSERT_NULL(user);
                }
                break;
            }
            case BREEZE_NODE_SEQUENCE:
            case BREEZE_NODE_SELECTOR:
                TEST_ASSERT_TRUE((uintptr_t)state % _Alignof(breeze_composite_state_t) == 0);
                break;
            case BREEZE_NODE_PARALLEL:
                TEST_ASSERT_TRUE((uintptr_t)state % _Alignof(breeze_parallel_child_state_t) == 0);
                break;
            case BREEZE_NODE_RANDOM_SELECTOR:
            case BREEZE_NODE_WEIGHTED_SELECTOR:
            case BREEZE_NODE_UTILITY_SELECTOR:
            case BREEZE_NODE_REPEAT:
            case BREEZE_NODE_RETRY:
            case BREEZE_NODE_TIMEOUT:
            case BREEZE_NODE_TIMEOUT_TIME:
            case BREEZE_NODE_COOLDOWN:
            case BREEZE_NODE_COOLDOWN_TIME:
            case BREEZE_NODE_SUCCEEDER:
            case BREEZE_NODE_FAILER:
                TEST_ASSERT_TRUE(false); /* Not present in this fixture. */
                break;
            case BREEZE_NODE_REPEAT_FOREVER:
            case BREEZE_NODE_REPEAT_UNTIL_FAILURE:
            case BREEZE_NODE_RETRY_UNTIL_SUCCESS:
            case BREEZE_NODE_CONDITION:
            case BREEZE_NODE_INVERTER:
                TEST_ASSERT_NULL(state);
                break;
        }
    }
}

static void test_independent_instances(void)
{
    const breeze_action_desc_t desc = {
        .tick = tick, .state_size = sizeof(uint64_t), .state_alignment = _Alignof(uint64_t),
    };
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    int a = 1;
    int b = 2;
    first = breeze_instance_create(tree, &a);
    second = breeze_instance_create(tree, &b);
    TEST_ASSERT_NOT_NULL(first);
    TEST_ASSERT_NOT_NULL(second);
    TEST_ASSERT_TRUE(first->memory != second->memory);
    TEST_ASSERT_TRUE(breeze_instance_get_context(first) == &a);
    TEST_ASSERT_TRUE(breeze_instance_get_context(second) == &b);
    TEST_ASSERT_TRUE(breeze_instance_get_tree(first) == breeze_instance_get_tree(second));
    const size_t offset = tree->nodes[1].data.action.user_state_offset;
    uint64_t* x = breeze_instance_state(first, offset);
    uint64_t* y = breeze_instance_state(second, offset);
    uint64_t* z = breeze_instance_state(first, tree->nodes[2].data.action.user_state_offset);
    *x = 17;
    *y = 23;
    *z = 42;
    TEST_ASSERT_EQUAL_UINT64(17, *x);
    TEST_ASSERT_EQUAL_UINT64(23, *y);
    TEST_ASSERT_EQUAL_UINT64(42, *z);
    breeze_composite_state_t* c = breeze_instance_state(first, tree->nodes[0].state_offset);
    c->running_child = 1;
    c = breeze_instance_state(second, tree->nodes[0].state_offset);
    TEST_ASSERT_EQUAL_UINT32(BREEZE_INVALID_NODE_INDEX, c->running_child);
    breeze_instance_destroy(first);
    first = NULL;
    TEST_ASSERT_EQUAL_UINT64(23, *y);
    TEST_ASSERT_TRUE(breeze_instance_get_tree(second) == tree);
    breeze_instance_destroy(second);
    second = NULL;
}

static void test_allocation_size_overflow(void)
{
    const breeze_action_desc_t desc = {
        .tick = tick,
        .state_size = SIZE_MAX - sizeof(breeze_action_state_t) - 1,
        .state_alignment = 1,
    };
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    build();
    TEST_ASSERT_TRUE(tree->instance_memory_size == SIZE_MAX - 1);
    TEST_ASSERT_NULL(breeze_instance_create(tree, NULL));
}

static void test_no_callbacks_on_create_destroy(void)
{
    build_mixed();
    first = breeze_instance_create(tree, NULL);
    TEST_ASSERT_NOT_NULL(first);
    breeze_instance_destroy(first);
    first = NULL;
    TEST_ASSERT_EQUAL_UINT32(0u, calls);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_stateless_instance);
    RUN_TEST(test_initial_state);
    RUN_TEST(test_alignment_and_inline_storage);
    RUN_TEST(test_independent_instances);
    RUN_TEST(test_allocation_size_overflow);
    RUN_TEST(test_no_callbacks_on_create_destroy);
    return UNITY_END();
}
