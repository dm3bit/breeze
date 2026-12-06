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
