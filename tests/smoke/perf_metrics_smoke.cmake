# A short smoke run writes a --perf-metrics file and perf_report summarises it. Run by ctest
# (label "smoke"): cmake -DZEBRA=… -DREPORT=… -DSHOW=… -DSETTINGS=… -DWORK=…
# -P perf_metrics_smoke.cmake
# It draws the 2D graph, as SETTINGS asks. Sandboxed: a copy of the show, a fake home, and the
# smoke run's own scratch folder.

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/fakehome")
file(COPY_FILE "${SHOW}" "${WORK}/show.json")

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "CFFIXED_USER_HOME=${WORK}/fakehome"
            "${ZEBRA}" --smoke --smoke-seconds 8 --smoke-cut-every 2 --perf-log-every 2
            --perf-metrics "${WORK}/metrics.jsonl" --smoke-settings "${SETTINGS}"
            "${WORK}/show.json"
    OUTPUT_VARIABLE run_output ERROR_VARIABLE run_output
    RESULT_VARIABLE run_status)

# 2 is a smoke run that played badly (e.g. a slow machine); this test is about the metrics.
if(NOT run_status EQUAL 0 AND NOT run_status EQUAL 2)
    message(FATAL_ERROR "the smoke run failed (${run_status}):\n${run_output}")
endif()

execute_process(
    COMMAND "${REPORT}" "${WORK}/metrics.jsonl"
    OUTPUT_VARIABLE report ERROR_VARIABLE report
    RESULT_VARIABLE report_status)
message("${report}")

if(NOT report_status EQUAL 0)
    message(FATAL_ERROR "perf_report failed (${report_status})")
endif()

foreach(expected "perf_report: " "frames " "latency to the screen" "  input " "  modulation "
                 "missed refreshes:" "gpu: " "cpu (average of one core):" "memory " "gl textures"
                 "engine syncs:")
    string(FIND "${report}" "${expected}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "perf_report's summary has no \"${expected}\"")
    endif()
endforeach()
