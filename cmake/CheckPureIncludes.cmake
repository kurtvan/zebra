# Fails the build if pure code includes, however far down, a header that draws or opens windows.
#
# cmake -DCOMPILER=<c++> -DSYSROOT=<sdk> -DINCLUDES=<a|b> -DSOURCES=<a|b> -DFORBIDDEN=<regex>
#       -P CheckPureIncludes.cmake
#
# INCLUDES are the folders the library searches, and SOURCES its files, headers too.

string(REPLACE "|" ";" include_folders "${INCLUDES}")
string(REPLACE "|" ";" sources "${SOURCES}")
set(flags -std=c++20 -w)
if(SYSROOT)
    list(APPEND flags -isysroot "${SYSROOT}")
endif()
foreach(folder IN LISTS include_folders)
    list(APPEND flags -I "${folder}")
endforeach()
foreach(source IN LISTS sources)
    list(APPEND flags -include "${source}")
endforeach()

# -M: only lists every file that's read. All of them in one go takes a tenth of a second.
execute_process(COMMAND "${COMPILER}" ${flags} -M -x c++ /dev/null
    OUTPUT_VARIABLE files_read ERROR_VARIABLE problem RESULT_VARIABLE status)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "Couldn't list what the pure code includes:\n${problem}")
endif()

string(REGEX MATCHALL "[^ \n\\]+" files_read "${files_read}")
list(FILTER files_read INCLUDE REGEX "${FORBIDDEN}")
if(files_read)
    list(GET files_read 0 first)
    message(FATAL_ERROR "This library is pure, but it includes\n  ${first}")
endif()
