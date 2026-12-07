add_executable(breeze_guard guard.c)
target_link_libraries(breeze_guard PRIVATE breeze::breeze)
breeze_configure_target(breeze_guard)

if(BREEZE_ENABLE_LTO)
    set_property(TARGET breeze_guard PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()

if(BREEZE_BUILD_TESTS)
    add_test(NAME example_guard COMMAND breeze_guard)
endif()

add_executable(breeze_advanced_guard advanced_guard.c)
target_link_libraries(breeze_advanced_guard PRIVATE breeze::breeze)
breeze_configure_target(breeze_advanced_guard)

if(BREEZE_ENABLE_LTO)
    set_property(TARGET breeze_advanced_guard PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()

if(BREEZE_BUILD_TESTS)
    add_test(NAME example_advanced_guard COMMAND breeze_advanced_guard)
endif()

add_executable(breeze_visualize visualize.c)
target_link_libraries(breeze_visualize PRIVATE breeze::breeze)
breeze_configure_target(breeze_visualize)
if(BREEZE_ENABLE_LTO)
    set_property(TARGET breeze_visualize PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()
if(BREEZE_BUILD_TESTS)
    add_test(NAME example_visualize COMMAND breeze_visualize)
endif()

add_executable(breeze_debug_guard debug_guard.c)
target_link_libraries(breeze_debug_guard PRIVATE breeze::breeze)
breeze_configure_target(breeze_debug_guard)
if(BREEZE_ENABLE_LTO)
    set_property(TARGET breeze_debug_guard PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()
if(BREEZE_BUILD_TESTS)
    add_test(NAME example_debug_guard COMMAND breeze_debug_guard --self-test)
    add_test(NAME example_debug_guard_cli
        COMMAND ${CMAKE_COMMAND}
            -DDEBUGGER=$<TARGET_FILE:breeze_debug_guard>
            -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/debug_guard_cli
            -DTRACE_ENABLED=${BREEZE_ENABLE_TRACE}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/debug_guard_cli.cmake)
endif()

add_executable(breeze_modular_guard modular_guard.c)
target_link_libraries(breeze_modular_guard PRIVATE breeze::breeze)
breeze_configure_target(breeze_modular_guard)
if(BREEZE_ENABLE_LTO)
    set_property(TARGET breeze_modular_guard PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()
if(BREEZE_BUILD_TESTS)
    add_test(NAME example_modular_guard COMMAND breeze_modular_guard)
    add_test(NAME example_modular_guard_dot
        COMMAND ${CMAKE_COMMAND}
            -DEXAMPLE=$<TARGET_FILE:breeze_modular_guard>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/modular_guard_cli.cmake)
endif()

foreach(example IN ITEMS minimal arena instance_pool dense_population selector_npc)
    add_executable(breeze_${example} ${example}.c)
    target_link_libraries(breeze_${example} PRIVATE breeze::breeze)
    breeze_configure_target(breeze_${example})
    if(BREEZE_ENABLE_LTO)
        set_property(TARGET breeze_${example} PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
    endif()
    if(BREEZE_BUILD_TESTS)
        add_test(NAME example_${example} COMMAND breeze_${example})
    endif()
endforeach()
