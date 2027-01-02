# Compiles through ccache when it's installed, so that worktrees share compiled files although
# their folders differ. The top CMakeLists.txt includes this before any target exists.
# Every setting is passed on the command line, so the user's own ccache config stays as it is.

# The cache folder and the debug-info flag below are macOS's; other systems skip ccache for now.
if(NOT APPLE)
    return()
endif()

option(GV_CCACHE "Compile through ccache, when it's installed" ON)
set(GV_CCACHE_DIR "$ENV{HOME}/Library/Caches/zebra-ccache" CACHE PATH "Zebra's compiler cache")
find_program(GV_CCACHE_PROGRAM ccache)

if(NOT GV_CCACHE OR NOT GV_CCACHE_PROGRAM)
    return()
endif()

# Someone's own launcher (-DCMAKE_CXX_COMPILER_LAUNCHER=...) wins.
foreach(language C CXX OBJC OBJCXX)
    if(CMAKE_${language}_COMPILER_LAUNCHER)
        return()
    endif()
endforeach()

# base_dir: paths inside this worktree reach the compiler as relative ones, the same in every
# worktree. absolute_paths_in_stderr: warnings and errors still name the whole path.
set(gv_ccache_command
    "${GV_CCACHE_PROGRAM}"
    "base_dir=${CMAKE_SOURCE_DIR}"
    "cache_dir=${GV_CCACHE_DIR}"
    "max_size=2GB"
    "absolute_paths_in_stderr=true")

foreach(language C CXX OBJC OBJCXX)
    set(CMAKE_${language}_COMPILER_LAUNCHER "${gv_ccache_command}")
endforeach()

# Debug info records the folder each file was compiled in. Name it from the worktree's top
# (build/src), so it's the same everywhere and lldb, run from the top, finds the sources.
cmake_path(IS_PREFIX CMAKE_SOURCE_DIR "${CMAKE_BINARY_DIR}" NORMALIZE gv_build_is_inside)
if(gv_build_is_inside)
    set(gv_target_dir "$<TARGET_PROPERTY:BINARY_DIR>")
    add_compile_options(
        "-fdebug-compilation-dir=$<PATH:RELATIVE_PATH,${gv_target_dir},${CMAKE_SOURCE_DIR}>")
endif()

message(STATUS "Compiler cache: ${GV_CCACHE_PROGRAM}, in ${GV_CCACHE_DIR}")
