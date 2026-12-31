#!/bin/bash
# Tests how many jobs scripts/check.sh builds with, on a copy of it in a temp folder, with
# stand-ins for cmake, ps and sysctl: nothing is built. Run by ctest (label "scripts"):
# test_check.sh PATH_TO_CHECK_SH

check_script="$1"
work="$(mktemp -d)/check script"
trap 'rm -rf "$(dirname "$work")"' EXIT
mkdir -p "$work/bin" "$work/scripts" "$work/build"
cp "$check_script" "$work/scripts/check.sh"
touch "$work/build/CMakeCache.txt" # so it doesn't configure
cd "$work"

printf '#!/bin/sh\necho "$@" > "%s/cmake.txt"\n' "$work" > bin/cmake
printf '#!/bin/sh\necho 8\n' > bin/sysctl
printf '#!/bin/sh\ncat "%s/processes.txt"\n' "$work" > bin/ps
chmod +x bin/cmake bin/sysctl bin/ps

expect_jobs() { # NAME JOBS PROCESS...: check.sh, beside those processes, builds with JOBS
    local name="$1" jobs="$2"
    shift 2
    printf '%s\n' "$@" > processes.txt
    PATH="$work/bin:$PATH" scripts/check.sh --build-only > output.txt 2>&1 \
        && grep -qx -e "--build build -j $jobs" cmake.txt \
        || { echo "FAILED: $name"; cat output.txt cmake.txt; exit 1; }
    echo "ok: $name"
}

unset GV_BUILD_JOBS
one="cmake --build build -j 8"
other="/opt/homebrew/bin/cmake --build build-release --target zebra -j 8"
shell="/bin/zsh -c cmake --build build"

expect_jobs "alone, every core" 8 "/sbin/launchd" "make -j 8"
expect_jobs "beside one build, half" 4 "$one"
expect_jobs "beside two builds, a third" 2 "$one" "$other"
expect_jobs "never fewer than two" 2 "$one" "$one" "$one" "$one" "$one" "$one"
expect_jobs "a shell that mentions a build doesn't count" 4 "$one" "$shell"

GV_BUILD_JOBS=3
export GV_BUILD_JOBS
expect_jobs "GV_BUILD_JOBS wins" 3 "$one"
