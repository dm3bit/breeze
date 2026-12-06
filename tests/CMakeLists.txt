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
