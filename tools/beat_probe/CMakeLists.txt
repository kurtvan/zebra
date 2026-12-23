# Runs the Beat node's tracker over an audio file or a synthetic song and prints what it hears.
add_executable(gv_beat_probe main.cpp)
set_target_properties(gv_beat_probe PROPERTIES OUTPUT_NAME beat_probe)
target_include_directories(gv_beat_probe PRIVATE "${PROJECT_SOURCE_DIR}/tests/engine")
target_link_libraries(gv_beat_probe PRIVATE gv_engine gv_io gv_warnings)
