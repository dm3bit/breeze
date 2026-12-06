add_executable(breeze_guard guard.c)
target_link_libraries(breeze_guard PRIVATE breeze::breeze)
breeze_configure_target(breeze_guard)

if(BREEZE_ENABLE_LTO)
    set_property(TARGET breeze_guard PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
endif()

if(BREEZE_BUILD_TESTS)
    add_test(NAME example_guard COMMAND breeze_guard)
endif()
