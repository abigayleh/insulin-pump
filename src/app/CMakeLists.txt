# Composition root. Wires core to the simulated HAL and exposes one facade to the UI.
add_library(pump_app STATIC
    pump_controller.cpp
)

target_link_libraries(pump_app PUBLIC pump_core pump_hal PRIVATE pump_warnings)
