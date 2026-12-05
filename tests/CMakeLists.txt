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

add_executable(test_breeze
    test_breeze.c
)

target_link_libraries(test_breeze PRIVATE
    breeze::breeze
    unity
)

breeze_configure_target(test_breeze)

add_test(
    NAME test_breeze
    COMMAND test_breeze
)