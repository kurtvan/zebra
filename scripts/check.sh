#!/bin/bash
# Builds and tests Zebra quietly: prints only compiler problems, failing tests and one summary
# line. Full logs go to <build folder>/check-*.log. Works with macOS's bash 3.2 and BSD tools.
#
# usage: scripts/check.sh [--build-only] [--tests REGEX] [--long] [Release|Debug]
# --long also runs the long soak tests (ctest label "soak"), e.g. after touching presets or memory.
#   no build type: the default build/ folder; a type uses build-release/ or build-debug/.
#   exit status: 0 if everything passed, 1 if not.
# Jobs: the cores, shared out evenly with the cmake builds already running; GV_BUILD_JOBS sets it.

set -u
cd "$(dirname "$0")/.." || exit 1

build_only=0
tests_regex=""
build_type=""
build_dir="build"
while [ $# -gt 0 ]; do
    case "$1" in
        --build-only) build_only=1 ;;
        --tests) shift; tests_regex="${1:-}" ;;
        --long) long_tests=1 ;;
        Release|Debug)
            build_type="$1"
            build_dir="build-$(echo "$1" | tr 'A-Z' 'a-z')" ;;
        *) echo "check.sh: unknown option $1"; exit 1 ;;
    esac
    shift
done

# The cores, divided by this build and the others already running (at least 2).
choose_job_count() {
    local cores other_builds jobs
    cores="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"
    other_builds="$(ps -Axo command= | grep -cE '^([^ ]*/)?cmake --build ')"
    jobs=$((cores / (other_builds + 1)))

    [ "$jobs" -lt 2 ] && jobs=2
    echo "$jobs"
}

jobs="${GV_BUILD_JOBS:-$(choose_job_count)}"
mkdir -p "$build_dir"
configure_log="$build_dir/check-configure.log"
build_log="$build_dir/check-build.log"
test_log="$build_dir/check-test.log"

# Prints each distinct line once, in order, at most $1 of them.
first_distinct() { awk '!seen[$0]++' | head -n "$1"; }

if [ ! -f "$build_dir/CMakeCache.txt" ]; then
    type_flag=""
    [ -n "$build_type" ] && type_flag="-DCMAKE_BUILD_TYPE=$build_type"
    if ! cmake -S . -B "$build_dir" $type_flag > "$configure_log" 2>&1; then
        grep -E "CMake Error" -A3 "$configure_log" | first_distinct 20
        echo "configure failed · full log: $configure_log"
        exit 1
    fi
fi

if ! cmake --build "$build_dir" -j "$jobs" > "$build_log" 2>&1; then
    problems="$(grep -E "error:|warning:|Undefined symbols|ld: " "$build_log" | first_distinct 20)"
    [ -z "$problems" ] && problems="$(tail -n 15 "$build_log")"
    echo "$problems"
    echo "build FAILED · full log: $build_log"
    exit 1
fi

warning_count="$(grep -cE "warning:" "$build_log")"
[ "$warning_count" != 0 ] && echo "($warning_count compiler warnings: grep warning: $build_log)"

if [ "$build_only" = 1 ]; then
    echo "build ok · full log: $build_log"
    exit 0
fi

regex_args=()
[ -n "$tests_regex" ] && regex_args=(-R "$tests_regex")
[ -z "${long_tests:-}" ] && regex_args+=(-LE soak) # the soaks take minutes; --long runs them
ctest --test-dir "$build_dir" -j "$jobs" --output-on-failure ${regex_args[@]+"${regex_args[@]}"} \
    > "$test_log" 2>&1
test_status=$?

summary="$(grep -E "tests passed, .* tests failed out of" "$test_log" | tail -n 1)"
total="$(echo "$summary" | sed -E 's/.*out of ([0-9]+).*/\1/')"
failed="$(echo "$summary" | sed -E 's/.* ([0-9]+) tests failed.*/\1/')"

if [ -z "$summary" ]; then
    tail -n 15 "$test_log"
    echo "build ok · tests did not run properly · full log: $test_log"
    exit 1
fi

if [ "$test_status" != 0 ]; then
    sed -n '/The following tests FAILED/,$p' "$test_log" | first_distinct 30
    grep -E "FAILED:|REQUIRE|CHECK|with expansion|^ +[0-9]+ (==|!=|<|>)|Exception|Segmentation|Assertion" \
        "$test_log" | first_distinct 30
    echo "build ok · $((total - failed))/$total tests passed, $failed FAILED · full log: $test_log"
    exit 1
fi

echo "build ok · $total/$total tests passed · full log: $test_log"
