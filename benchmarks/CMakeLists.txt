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
