find_package(GTest REQUIRED)
include(GoogleTest)

add_executable(astralog_tests
    test_data.cpp
    test_io.cpp
    test_input.cpp
    test_pipeline.cpp
    test_sensors.cpp
    test_rules.cpp
)

target_link_libraries(astralog_tests PRIVATE
    astralog_core
    GTest::gtest
    GTest::gtest_main
)

target_include_directories(astralog_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Absolute path to the bundled example configs, so tests can load the real
# Current_sensors_*.yaml / Current_rules_*.json shipped with the repo.
target_compile_definitions(astralog_tests PRIVATE
    ASTRALOG_EXAMPLE_DATA_DIR="${CMAKE_SOURCE_DIR}/example_data"
    ASTRALOG_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data"
)

gtest_discover_tests(astralog_tests)
