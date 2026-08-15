add_executable(pump_tests
    core/units_test.cpp
)

target_link_libraries(pump_tests PRIVATE pump_core pump_warnings GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(pump_tests)
