# Pure therapy logic. Deliberately links nothing but the standard library:
# no Qt, no I/O, no wall clock. If this target ever needs Qt, the design is wrong.
add_library(pump_core STATIC
    util/error.cpp
    util/panic.cpp
    log/event_log.cpp
    state/pump_state_machine.cpp
    safety/alarm_manager.cpp
    safety/safety_monitor.cpp
    safety/occlusion_detector.cpp
    delivery/basal_profile.cpp
    delivery/basal_scheduler.cpp
    delivery/iob_tracker.cpp
    delivery/bolus_calculator.cpp
    delivery/extended_bolus.cpp
)

target_link_libraries(pump_core PUBLIC pump_includes PRIVATE pump_warnings)
