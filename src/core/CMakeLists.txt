# Pure therapy logic. Deliberately links nothing but the standard library:
# no Qt, no I/O, no wall clock. If this target ever needs Qt, the design is wrong.
add_library(pump_core STATIC
    util/error.cpp
    util/panic.cpp
)

target_link_libraries(pump_core PUBLIC pump_includes PRIVATE pump_warnings)
