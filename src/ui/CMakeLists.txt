# Qt widgets. Presentation only — this target links pump_app, never the HAL directly.
set(CMAKE_AUTOMOC ON)

add_library(pump_ui STATIC
    theme.cpp
    ui_primitives.cpp
    trace_chart.cpp
    basal_profile_bars.cpp
    device_face.cpp
    instrument_panels.cpp
    main_window.cpp
    bolus_wizard_dialog.cpp
)

target_link_libraries(pump_ui PUBLIC pump_app Qt6::Widgets PRIVATE pump_warnings)

# The chrome reports the real build version rather than a hard-coded string.
target_compile_definitions(pump_ui PRIVATE PUMP_SIM_VERSION="${PROJECT_VERSION}")
