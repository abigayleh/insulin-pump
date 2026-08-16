cmake_minimum_required(VERSION 3.20)
project(pump_sim VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

option(BUILD_TESTING "Build the unit test suite" ON)
option(PUMP_BUILD_GUI "Build the Qt GUI (auto-disabled if Qt6 is absent)" ON)

# Warnings are applied only to our own targets, never to fetched third-party code.
# -Wswitch-enum + -Werror is what makes an unhandled state a compile error, which is
# the mechanism behind the "state transitions are explicit and total" convention.
add_library(pump_warnings INTERFACE)
target_compile_options(pump_warnings INTERFACE
    -Wall -Wextra -Wpedantic -Werror
    -Wswitch-enum -Wshadow -Wnon-virtual-dtor -Woverloaded-virtual
    -Wold-style-cast -Wcast-align -Wconversion -Wdouble-promotion -Wformat=2)

add_library(pump_includes INTERFACE)
target_include_directories(pump_includes INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)

if(PUMP_BUILD_GUI)
    find_package(Qt6 6.2 QUIET COMPONENTS Widgets)
    if(NOT Qt6_FOUND)
        message(WARNING "Qt6 not found - building headless. Core and tests are unaffected.")
        set(PUMP_BUILD_GUI OFF)
    endif()
endif()

add_subdirectory(src/core)
add_subdirectory(src/hal)
add_subdirectory(src/app)
if(PUMP_BUILD_GUI)
    add_subdirectory(src/ui)
endif()

add_executable(pump_sim src/app/main.cpp)
target_link_libraries(pump_sim PRIVATE pump_warnings)
if(PUMP_BUILD_GUI)
    # pump_ui links pump_app publicly, so it arrives transitively.
    target_link_libraries(pump_sim PRIVATE pump_ui)
    target_compile_definitions(pump_sim PRIVATE PUMP_GUI_ENABLED)
else()
    target_link_libraries(pump_sim PRIVATE pump_app)
endif()

if(BUILD_TESTING)
    enable_testing()
    include(FetchContent)
    FetchContent_Declare(googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.15.2)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
    add_subdirectory(tests)
endif()

message(STATUS "pump_sim ${PROJECT_VERSION}  GUI=${PUMP_BUILD_GUI}  TESTS=${BUILD_TESTING}")
