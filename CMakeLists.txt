cmake_minimum_required(VERSION 3.24)

project(Zebra VERSION 0.1.0 LANGUAGES C CXX)

# Objective-C and Objective-C++ are only for the Mac build.
if(APPLE)
    enable_language(OBJC OBJCXX)
endif()

# The app name lives here only; everything else derives from it (see src/common/app_info.hpp.in).
# The executable is build/src/zebra (the target in src/CMakeLists.txt).
set(GV_APP_NAME "Zebra")
set(GV_BUNDLE_ID "com.kurtvan.zebra")
# The app's name before Zebra: its settings and logs folders are copied to Zebra's on first launch.
set(GV_LEGACY_APP_NAME "Govtech Visualizer")

# The code that draws and the app. The Mac builds it; Windows and Linux build only the common
# library for now, and this turns on for Windows later.
if(APPLE)
    set(GV_BUILD_DRAWING_DEFAULT ON)
else()
    set(GV_BUILD_DRAWING_DEFAULT OFF)
endif()
option(GV_BUILD_DRAWING "Build the code that draws, and the app" ${GV_BUILD_DRAWING_DEFAULT})

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
endif()
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

option(GV_BUILD_TESTS "Build the unit tests" ON)
option(GV_SPIKE "Build the milestone 1 compile spike tool with timing instrumentation patches" OFF)

include(CompilerCache) # before any target, so third-party code is cached too
if(GV_BUILD_DRAWING)
    include(ProjectMPatched)
endif()
include(Dependencies)

# Warnings for our own targets only (third-party code keeps its own flags).
add_library(gv_warnings INTERFACE)
if(MSVC)
    target_compile_options(gv_warnings INTERFACE
        /W4 /wd4100 /permissive- /utf-8 /Zc:__cplusplus /Zc:preprocessor)
    target_compile_definitions(gv_warnings INTERFACE
        NOMINMAX WIN32_LEAN_AND_MEAN _USE_MATH_DEFINES _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(gv_warnings INTERFACE -Wall -Wextra -Wno-unused-parameter)
endif()

add_subdirectory(src)

if(GV_BUILD_DRAWING)
    # For Zebra.app, which scripts/make-app.sh puts together around the built program.
    configure_file(src/app/macos/Info.plist.in "${CMAKE_BINARY_DIR}/Info.plist" @ONLY)

    # Publishes a Syphon test pattern, for checking Syphon input by hand.
    add_subdirectory(tools/syphon_test_server)
    # Sends CC 20 from a virtual MIDI source, for checking MIDI input and hot-plugging by hand.
    add_subdirectory(tools/midi_test_sender)
    # Summarises a --perf-metrics file (fps, GPU, CPU, what grew), so agents read runs as text.
    add_subdirectory(tools/perf_report)
    # Runs the Beat node's tracker over an audio file and prints its onsets, tempo and locks.
    add_subdirectory(tools/beat_probe)
    # The node graph drawn in 3D (src/graphview/), to try by hand.
    add_subdirectory(tools/node_prototype)
endif()

# Prints brightness numbers for a smoke snapshot, so agents need not look at it. Built on all systems.
add_subdirectory(tools/image_stats)

if(GV_SPIKE)
    add_subdirectory(tools/spike_compile)
endif()

if(GV_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
