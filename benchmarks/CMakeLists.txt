if(NOT EXISTS "${PROJECT_SOURCE_DIR}/vendors/ubench/ubench.h")
    message(FATAL_ERROR
        "ubench is missing. Run: git submodule update --init --recursive"
    )
endif()

add_library(breeze_ubench INTERFACE)
target_include_directories(breeze_ubench SYSTEM INTERFACE
    "${PROJECT_SOURCE_DIR}/vendors/ubench"
)
if(UNIX)
    target_link_libraries(breeze_ubench INTERFACE m)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_definitions(breeze_ubench INTERFACE _POSIX_C_SOURCE=200809L)
endif()

# Current production microbenchmarks. The population acceptance runners in
# scripts/ compile their own frozen inputs with explicit compiler flags.
function(breeze_add_benchmark target)
    add_executable(${target} ${ARGN})
    target_link_libraries(${target} PRIVATE breeze::breeze breeze_ubench)
    breeze_configure_target(${target})
    if(BREEZE_ENABLE_LTO)
        set_property(TARGET ${target} PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
    endif()
endfunction()

foreach(target IN ITEMS bench_runtime bench_memory bench_reactive bench_parallel
        bench_agents bench_std bench_observe bench_trace_agents)
    breeze_add_benchmark(${target} ${target}.c)
endforeach()

# Layout reporting in these development fixtures intentionally inspects
# private structs; it is not part of the public API.
foreach(target IN ITEMS bench_compose bench_storage_agents bench_arena_build)
    breeze_add_benchmark(${target} ${target}.c)
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/src")
endforeach()

# Linux-specific lifecycle/RSS probes; production library remains portable.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    foreach(target IN ITEMS bench_alloc bench_cancel bench_storage_lifecycle)
        breeze_add_benchmark(${target} ${target}.c)
        target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/src")
    endforeach()

    breeze_add_benchmark(bench_schedule_large_period bench_schedule_large_period.c)

    # Check the external worker-pool helper used by the acceptance runners.
    # This is not a Breeze production test and is run explicitly.
    find_package(Threads REQUIRED)
    add_executable(bt11p4_4_pool_check bt11p4_4_pool_check.c bt11p4_4_pool.c)
    target_compile_definitions(bt11p4_4_pool_check PRIVATE _GNU_SOURCE)
    target_link_libraries(bt11p4_4_pool_check PRIVATE Threads::Threads)
    breeze_configure_target(bt11p4_4_pool_check)
endif()
