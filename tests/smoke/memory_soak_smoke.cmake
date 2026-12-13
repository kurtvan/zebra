# A memory soak: a show of the test presets cut every second for 100 s, its memory measured by
# --perf-metrics and perf_report. Fails when memory rises faster than MAX_MB_PER_MINUTE after
# warm-up, or projectM's shader programs keep growing (a preset re-compiling on every cut: on
# macOS each compile keeps driver memory for good, #408). Run by ctest (label "soak"):
# cmake -DZEBRA=… -DREPORT=… -DPRESETS=… -DWORK=… -DMAX_MB_PER_MINUTE=… -P memory_soak_smoke.cmake
# Sandboxed: a show written here, a fake home, and the smoke run's own scratch folder.

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/fakehome")

# Nine scenes, each one preset, three of each test preset: every cut loads a preset again.
set(scenes "")
set(index 0)
foreach(round 1 2 3)
    foreach(preset clock feedback red)
        if(index GREATER 0)
            string(APPEND scenes ",")
        endif()
        string(APPEND scenes "{\"id\":\"s${index}\",\"name\":\"${preset} ${round}\","
            "\"midi\":{\"cc20Value\":${index}},\"graph\":{\"nodes\":["
            "{\"id\":\"viewport\",\"type\":\"viewport\",\"x\":600,\"y\":0},"
            "{\"id\":\"milkdrop-1\",\"type\":\"milkdropPreset\","
            "\"path\":\"${PRESETS}/${preset}.milk\",\"x\":300,\"y\":0}],"
            "\"wires\":[{\"from\":\"milkdrop-1\",\"to\":\"viewport\",\"input\":0}]}}")
        math(EXPR index "${index} + 1")
    endforeach()
endforeach()
file(WRITE "${WORK}/show.json" "{\"version\":7,\"name\":\"Memory soak\",\"scenes\":[${scenes}]}")

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "CFFIXED_USER_HOME=${WORK}/fakehome"
            "${ZEBRA}" --smoke --smoke-no-editor --smoke-seconds 100 --smoke-cut-every 1
            --perf-metrics "${WORK}/metrics.jsonl" "${WORK}/show.json"
    OUTPUT_VARIABLE run_output ERROR_VARIABLE run_output
    RESULT_VARIABLE run_status)

# 2 is a smoke run that played badly (e.g. a slow machine); this test is about memory.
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

string(REGEX MATCH "memory slope +([-+0-9.]+) MB a minute" found "${report}")
if(NOT found)
    message(FATAL_ERROR "perf_report's summary has no memory slope")
endif()

set(slope "${CMAKE_MATCH_1}")
if(slope GREATER MAX_MB_PER_MINUTE)
    message(FATAL_ERROR "memory grew ${slope} MB a minute after warm-up "
                        "(at most ${MAX_MB_PER_MINUTE} allowed)")
endif()

string(REGEX MATCH "cache projectm programs[^\n]*GROWING" programs_growing "${report}")
string(FIND "${report}" "cache projectm programs" listed)
if(listed EQUAL -1 OR programs_growing)
    message(FATAL_ERROR "projectM's shader programs aren't counted, or keep growing")
endif()
