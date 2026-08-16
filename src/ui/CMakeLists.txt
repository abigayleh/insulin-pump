# Qt widgets. Presentation only — this target links pump_app, never the HAL directly.
set(CMAKE_AUTOMOC ON)

add_library(pump_ui STATIC
    main_window.cpp
    bolus_wizard_dialog.cpp
)

target_link_libraries(pump_ui PUBLIC pump_app Qt6::Widgets PRIVATE pump_warnings)
