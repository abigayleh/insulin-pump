add_executable(pump_tests
    core/units_test.cpp
    core/clock_test.cpp
    core/event_log_test.cpp
    core/alarm_manager_test.cpp
    core/state_machine_test.cpp
    core/safety_monitor_test.cpp
    core/basal_test.cpp
    core/iob_tracker_test.cpp
    core/bolus_calculator_test.cpp
    core/extended_bolus_test.cpp
)

target_link_libraries(pump_tests PRIVATE pump_core pump_warnings GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(pump_tests)
