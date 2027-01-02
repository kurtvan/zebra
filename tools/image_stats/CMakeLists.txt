# Prints brightness numbers for a snapshot (see scripts/check.sh and docs/issues/AGENTS.md).
add_library(gv_image_stats STATIC ImageStats.cpp)
target_include_directories(gv_image_stats PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(gv_image_stats PUBLIC cxx_std_20)
target_link_libraries(gv_image_stats PRIVATE gv_warnings)

add_executable(gv_image_stats_tool main.cpp)
set_target_properties(gv_image_stats_tool PROPERTIES OUTPUT_NAME gv_image_stats)
target_include_directories(gv_image_stats_tool SYSTEM PRIVATE "${stb_SOURCE_DIR}")
target_link_libraries(gv_image_stats_tool PRIVATE gv_image_stats gv_warnings)
