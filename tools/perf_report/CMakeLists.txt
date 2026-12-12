# Summarises a --perf-metrics file: fps and worst frames, GPU and CPU, and what grew.
add_library(gv_perf_report STATIC PerfReport.cpp PerfReport.hpp)
target_include_directories(gv_perf_report PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(gv_perf_report PUBLIC cxx_std_20)
target_link_libraries(gv_perf_report PUBLIC nlohmann_json::nlohmann_json PRIVATE gv_warnings)

add_executable(gv_perf_report_tool main.cpp)
set_target_properties(gv_perf_report_tool PROPERTIES OUTPUT_NAME perf_report)
target_link_libraries(gv_perf_report_tool PRIVATE gv_perf_report gv_warnings)
