if(NOT EXISTS "${PROJECT_SOURCE_DIR}/vendors/ubench/ubench.h")
    message(FATAL_ERROR
        "ubench is missing. Run: git submodule update --init --recursive"
    )
endif()

add_library(breeze_ubench INTERFACE)

target_include_directories(breeze_ubench
    SYSTEM INTERFACE
        "${PROJECT_SOURCE_DIR}/vendors/ubench"
)

if(UNIX)
    target_link_libraries(breeze_ubench INTERFACE m)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_definitions(breeze_ubench INTERFACE
        _POSIX_C_SOURCE=200809L
    )
endif()

add_executable(bench_breeze
    bench_breeze.c
)

target_link_libraries(bench_breeze PRIVATE
    breeze::breeze
    breeze_ubench
)

breeze_configure_target(bench_breeze)

if(BREEZE_ENABLE_LTO)
    set_property(
        TARGET bench_breeze
        PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE
    )
endif()

add_executable(bench_runtime
    bench_runtime.c
)

target_link_libraries(bench_runtime PRIVATE
    breeze::breeze
    breeze_ubench
)

breeze_configure_target(bench_runtime)

if(BREEZE_ENABLE_LTO)
    set_property(
        TARGET bench_runtime
        PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE
    )
endif()
add_executable(bench_memory bench_memory.c)
target_link_libraries(bench_memory PRIVATE breeze::breeze breeze_ubench)
breeze_configure_target(bench_memory)
if(BREEZE_ENABLE_LTO)
    set_property(TARGET bench_memory PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()

add_executable(bench_reactive bench_reactive.c)
target_link_libraries(bench_reactive PRIVATE breeze::breeze breeze_ubench)
breeze_configure_target(bench_reactive)
if(BREEZE_ENABLE_LTO)
    set_property(TARGET bench_reactive PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()

add_executable(bench_parallel bench_parallel.c)
target_link_libraries(bench_parallel PRIVATE breeze::breeze breeze_ubench)
breeze_configure_target(bench_parallel)
if(BREEZE_ENABLE_LTO)
    set_property(TARGET bench_parallel PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()

add_executable(bench_agents bench_agents.c)
target_link_libraries(bench_agents PRIVATE breeze::breeze breeze_ubench)
breeze_configure_target(bench_agents)
if(BREEZE_ENABLE_LTO)
    set_property(TARGET bench_agents PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()

# Linux-specific allocation and RSS probe; production library remains portable.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(bench_alloc bench_alloc.c)
    target_link_libraries(bench_alloc PRIVATE breeze::breeze)
    target_include_directories(bench_alloc PRIVATE "${PROJECT_SOURCE_DIR}/src")
    target_compile_definitions(bench_alloc PRIVATE _POSIX_C_SOURCE=200809L)
    breeze_configure_target(bench_alloc)
    if(BREEZE_ENABLE_LTO)
        set_property(TARGET bench_alloc PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
    endif()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(bench_cancel bench_cancel.c)
    target_link_libraries(bench_cancel PRIVATE breeze::breeze)
    target_include_directories(bench_cancel PRIVATE "${PROJECT_SOURCE_DIR}/src")
    target_compile_definitions(bench_cancel PRIVATE _POSIX_C_SOURCE=200809L)
    breeze_configure_target(bench_cancel)
    if(BREEZE_ENABLE_LTO)
        set_property(TARGET bench_cancel PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
    endif()
endif()

# BT11P.5.2a: isolated frequency-group differential verification.
add_executable(bt11p5_2_check
    bt11p5_1_schedule.c
    bt11p5_2_schedule.c
    bt11p5_2_check.c
)
target_link_libraries(bt11p5_2_check PRIVATE breeze::breeze)
breeze_configure_target(bt11p5_2_check)
if(BREEZE_BUILD_TESTS)
    add_test(NAME bt11p5_2_check COMMAND bt11p5_2_check)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(bench_schedule_5_2 bench_schedule_5_2.c bt11p5_1_schedule.c bt11p5_2_schedule.c)
    target_compile_definitions(bench_schedule_5_2 PRIVATE _POSIX_C_SOURCE=200809L)
    breeze_configure_target(bench_schedule_5_2)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(bench_population_5_2 bench_population_5_2.c bt11p5_1_schedule.c bt11p5_2_schedule.c)
    target_compile_definitions(bench_population_5_2 PRIVATE _POSIX_C_SOURCE=200809L BT11P3C_LAYOUT=2)
    target_link_libraries(bench_population_5_2 PRIVATE breeze::breeze)
    breeze_configure_target(bench_population_5_2)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(bench_population_5_3 bench_population_5_3.c bt11p5_3_phase.c bt11p5_1_schedule.c bt11p5_2_schedule.c)
    target_compile_definitions(bench_population_5_3 PRIVATE _POSIX_C_SOURCE=200809L BT11P3C_LAYOUT=2)
    target_link_libraries(bench_population_5_3 PRIVATE breeze::breeze)
    breeze_configure_target(bench_population_5_3)
endif()

add_executable(bt11p5_3_check bt11p5_3_check.c bt11p5_3_phase.c bt11p5_1_schedule.c bt11p5_2_schedule.c)
breeze_configure_target(bt11p5_3_check)
if(BREEZE_BUILD_TESTS)
    add_test(NAME bt11p5_3_check COMMAND bt11p5_3_check)
endif()

add_executable(bt11p5_3b1_check bt11p5_3b1_check.c bt11p5_3_weighted.c bt11p5_3_phase.c bt11p5_1_schedule.c bt11p5_2_schedule.c)
breeze_configure_target(bt11p5_3b1_check)
if(BREEZE_BUILD_TESTS)
    add_test(NAME bt11p5_3b1_check COMMAND bt11p5_3b1_check)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(bench_population_5_3b2 bench_population_5_3b2.c bt11p5_3_weighted.c bt11p5_3_phase.c bt11p5_1_schedule.c bt11p5_2_schedule.c)
    target_compile_definitions(bench_population_5_3b2 PRIVATE _POSIX_C_SOURCE=200809L BT11P3C_LAYOUT=2)
    target_link_libraries(bench_population_5_3b2 PRIVATE breeze::breeze)
    breeze_configure_target(bench_population_5_3b2)
endif()

add_executable(bt11p5_3c1_check bt11p5_3c1_check.c bt11p5_3_recovery.c bt11p5_3_phase.c bt11p5_1_schedule.c)
breeze_configure_target(bt11p5_3c1_check)
if(BREEZE_BUILD_TESTS)
    add_test(NAME bt11p5_3c1_check COMMAND bt11p5_3c1_check)
endif()

add_executable(bt11p5_3c2a_check bt11p5_3c2a_check.c bt11p5_3_recovery_grouped.c bt11p5_3_recovery.c bt11p5_3_phase.c bt11p5_1_schedule.c bt11p5_2_schedule.c)
breeze_configure_target(bt11p5_3c2a_check)
if(BREEZE_BUILD_TESTS)
    add_test(NAME bt11p5_3c2a_check COMMAND bt11p5_3c2a_check)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(bench_recovery_5_3c2 bench_recovery_5_3c2.c bt11p5_3_recovery_grouped.c bt11p5_3_recovery.c bt11p5_3_phase.c bt11p5_1_schedule.c bt11p5_2_schedule.c)
    target_compile_definitions(bench_recovery_5_3c2 PRIVATE _POSIX_C_SOURCE=200809L)
    breeze_configure_target(bench_recovery_5_3c2)
endif()

add_executable(bt11p5_3c2b1_check bt11p5_3c2b1_check.c bt11p5_3_recovery_refined.c bt11p5_3_recovery_grouped.c bt11p5_3_recovery.c bt11p5_3_phase.c bt11p5_1_schedule.c bt11p5_2_schedule.c)
breeze_configure_target(bt11p5_3c2b1_check)
if(BREEZE_BUILD_TESTS)
    add_test(NAME bt11p5_3c2b1_check COMMAND bt11p5_3c2b1_check)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(bench_recovery_5_3c2b1 bench_recovery_5_3c2b1.c bt11p5_3_recovery_refined.c bt11p5_3_recovery_grouped.c bt11p5_3_recovery.c bt11p5_3_phase.c bt11p5_1_schedule.c bt11p5_2_schedule.c)
    target_compile_definitions(bench_recovery_5_3c2b1 PRIVATE _POSIX_C_SOURCE=200809L)
    breeze_configure_target(bench_recovery_5_3c2b1)
endif()

add_executable(bt11p5_4_check bt11p5_4_check.c bt11p5_4_dynamic.c bt11p5_1_schedule.c)
breeze_configure_target(bt11p5_4_check)
if(BREEZE_BUILD_TESTS)
    add_test(NAME bt11p5_4_check COMMAND bt11p5_4_check)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(bench_schedule_5_4 bench_schedule_5_4.c bt11p5_4_dynamic.c bt11p5_1_schedule.c bt11p5_2_schedule.c bt11p5_3_phase.c)
    target_compile_definitions(bench_schedule_5_4 PRIVATE _POSIX_C_SOURCE=200809L)
    breeze_configure_target(bench_schedule_5_4)
endif()

add_executable(bt11p6_check bt11p6_check.c bt11p6_wake.c bt11p5_4_dynamic.c)
breeze_configure_target(bt11p6_check)
if(BREEZE_BUILD_TESTS)
    add_test(NAME bt11p6_check COMMAND bt11p6_check)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(bench_wake_6 bench_wake_6.c bt11p6_wake.c bt11p5_4_dynamic.c bt11p5_3_phase.c)
    target_compile_definitions(bench_wake_6 PRIVATE _POSIX_C_SOURCE=200809L BT11P3C_LAYOUT=2)
    target_link_libraries(bench_wake_6 PRIVATE breeze::breeze)
    breeze_configure_target(bench_wake_6)
endif()
