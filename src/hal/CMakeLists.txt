# Simulated hardware behind the interfaces in interfaces.h.
add_library(pump_hal STATIC
    simulated_devices.cpp
)

target_link_libraries(pump_hal PUBLIC pump_core PRIVATE pump_warnings)
