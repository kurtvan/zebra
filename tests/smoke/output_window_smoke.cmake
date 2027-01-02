# A short smoke run with the output window open, hidden, whose display is unplugged and plugged
# in again. Run by ctest (label "smoke"):
# cmake -DZEBRA=… -DSHOW=… -DSETTINGS=… -DWORK=… -P output_window_smoke.cmake
# It draws the 2D graph, as SETTINGS asks. Sandboxed: a copy of the show, a fake home, and the
# smoke run's own scratch folder.

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/fakehome")
file(COPY_FILE "${SHOW}" "${WORK}/show.json")

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "HOME=${WORK}/fakehome" "CFFIXED_USER_HOME=${WORK}/fakehome"
            "${ZEBRA}" --smoke --smoke-seconds 12 --smoke-output --smoke-output-unplug
            --smoke-menu-open 1
            --smoke-settings "${SETTINGS}"
            "${WORK}/show.json"
    OUTPUT_VARIABLE run_output ERROR_VARIABLE run_output
    RESULT_VARIABLE run_status)

string(REGEX MATCHALL "\\[output\\] (open on|closed)" steps "${run_output}")
set(expected "[output] open on;[output] closed;[output] open on;[output] closed")

if(NOT "${steps}" STREQUAL "${expected}")
    message(FATAL_ERROR "the output window went \"${steps}\" (exit ${run_status}):\n${run_output}")
endif()

if(run_output MATCHES "the show stopped while a menu was open")
    message(FATAL_ERROR "an open menu stopped the show:\n${run_output}")
endif()

# A slow machine may fail the run for holding frames, but the window must have shown some.
if(NOT run_output MATCHES "output [0-9]+ fps")
    message(FATAL_ERROR "the output window showed no frames:\n${run_output}")
endif()
