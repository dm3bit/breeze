cmake_minimum_required(VERSION 3.20)

project(breeze
    VERSION 0.1.0
    DESCRIPTION "Lightweight behavior tree library for C"
    LANGUAGES C
)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Determine whether Breeze is built as a standalone project.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(BREEZE_STANDALONE ON)
else()
    set(BREEZE_STANDALONE OFF)
endif()

option(BREEZE_BUILD_TESTS "Build unit tests" ${BREEZE_STANDALONE})
option(BREEZE_BUILD_BENCHMARKS "Build benchmarks" OFF)
option(BREEZE_BUILD_EXAMPLES "Build examples" OFF)
option(BREEZE_ENABLE_SANITIZERS "Enable sanitizers" OFF)
option(BREEZE_ENABLE_TRACE "Enable execution tracing" OFF)
option(BREEZE_ENABLE_LTO "Enable link-time optimization" OFF)

# Compiler configuration for first-party targets.
function(breeze_configure_target target)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wshadow
        )
    elseif(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    endif()
endfunction()

# Production library.
add_library(breeze STATIC
    src/breeze.c
    src/allocator.c
    src/tree.c
    src/builder.c
    src/instance.c
    src/runtime.c
    src/batch.c
    src/scheduler.c
    src/cancel.c
    src/std.c
    src/inspect.c
    src/trace.c
    src/visualize.c
)

add_library(breeze::breeze ALIAS breeze)

target_compile_features(breeze PUBLIC c_std_17)

target_include_directories(breeze
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

breeze_configure_target(breeze)

if(BREEZE_ENABLE_TRACE)
    target_compile_definitions(breeze PUBLIC BREEZE_ENABLE_TRACE=1)
endif()

# Sanitizers.
if(BREEZE_ENABLE_SANITIZERS)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(breeze PUBLIC
            -fsanitize=address,undefined
            -fno-omit-frame-pointer
        )

        target_link_options(breeze PUBLIC
            -fsanitize=address,undefined
        )
    else()
        message(FATAL_ERROR
            "Breeze sanitizers require GCC or Clang"
        )
    endif()
endif()

# Link-time optimization.
if(BREEZE_ENABLE_LTO)
    include(CheckIPOSupported)

    check_ipo_supported(
        RESULT breeze_ipo_supported
        OUTPUT breeze_ipo_error
        LANGUAGES C
    )

    if(NOT breeze_ipo_supported)
        message(FATAL_ERROR
            "Breeze LTO is not supported: ${breeze_ipo_error}"
        )
    endif()

    set_property(
        TARGET breeze
        PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE
    )
endif()

# Development targets.
if(BREEZE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(BREEZE_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()

if(BREEZE_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()