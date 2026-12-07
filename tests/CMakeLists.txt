if(NOT EXISTS "${PROJECT_SOURCE_DIR}/vendors/unity/CMakeLists.txt")
    message(FATAL_ERROR
        "Unity is missing. Run: git submodule update --init --recursive"
    )
endif()

add_subdirectory(
    "${PROJECT_SOURCE_DIR}/vendors/unity"
    "${CMAKE_CURRENT_BINARY_DIR}/unity"
    EXCLUDE_FROM_ALL
)

function(breeze_add_test target)
    add_executable(${target} ${ARGN})
    target_link_libraries(${target} PRIVATE breeze::breeze unity)
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/src")
    breeze_configure_target(${target})
    add_test(NAME ${target} COMMAND ${target})
endfunction()

breeze_add_test(test_breeze test_breeze.c)
breeze_add_test(test_builder test_builder.c)
breeze_add_test(test_instance test_instance.c)
breeze_add_test(test_runtime test_runtime.c)
breeze_add_test(test_state_layout test_state_layout.c)
breeze_add_test(test_tree test_tree.c)
breeze_add_test(test_memory test_memory.c)

breeze_add_test(test_reactive test_reactive.c)

breeze_add_test(test_parallel test_parallel.c)

breeze_add_test(test_decorators test_decorators.c)

breeze_add_test(test_stateful_index test_stateful_index.c)

breeze_add_test(test_std test_std.c)

breeze_add_test(test_owned_parameters test_owned_parameters.c)

# GNU-compatible linker wrapping is used only for Linux allocation-failure tests.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" AND NOT BREEZE_ENABLE_LTO)
    breeze_add_test(test_owned_oom test_owned_oom.c)
    target_link_options(test_owned_oom PRIVATE "LINKER:--wrap=malloc" "LINKER:--wrap=realloc")
endif()

breeze_add_test(test_timeout test_timeout.c)
breeze_add_test(test_cooldown test_cooldown.c)

breeze_add_test(test_unbounded_repetition test_unbounded_repetition.c)

breeze_add_test(test_inspect test_inspect.c)

breeze_add_test(test_instance_inspect test_instance_inspect.c)

breeze_add_test(test_trace test_trace.c)

breeze_add_test(test_visualize test_visualize.c)

breeze_add_test(test_trace_order test_trace_order.c)
breeze_add_test(test_compose test_compose.c)
breeze_add_test(test_compose_equivalence test_compose_equivalence.c)

breeze_add_test(test_allocator test_allocator.c)

breeze_add_test(test_builder_allocator test_builder_allocator.c)

breeze_add_test(test_instance_allocator test_instance_allocator.c)

# Scheduler timing integration: historical periodic and production wake paths.
breeze_add_test(test_scheduled_timing test_scheduled_timing.c
    "${PROJECT_SOURCE_DIR}/benchmarks/bt11p5_4_dynamic.c")
target_include_directories(test_scheduled_timing PRIVATE "${PROJECT_SOURCE_DIR}/benchmarks")

breeze_add_test(test_batch test_batch.c)

breeze_add_test(test_scheduler test_scheduler.c)

breeze_add_test(test_random_selector test_random_selector.c)

breeze_add_test(test_weighted_selector test_weighted_selector.c)

breeze_add_test(test_utility_selector test_utility_selector.c)
