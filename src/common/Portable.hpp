// Small portability helpers the common library needs on every system: a local time and a
// printf-format attribute. They let gv_common build on Windows and Linux as well as the Mac.

#pragma once

#include <ctime>
#include <time.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace gv {

/// The local time for `seconds`, as a std::tm. localtime_s on Windows, localtime_r elsewhere.
inline auto LocalTime(std::time_t seconds) -> std::tm
{
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &seconds);
#else
    localtime_r(&seconds, &local);
#endif
    return local;
}

/// This process's id.
inline auto ProcessId() -> int
{
#if defined(_WIN32)
    return static_cast<int>(GetCurrentProcessId());
#else
    return static_cast<int>(::getpid());
#endif
}

} // namespace gv

/// Marks a printf-style function so clang and gcc check its format string. MSVC has no equivalent,
/// so on MSVC it expands to nothing. GV_PRINTF_LIKE(formatIndex, firstArgument).
#if defined(__clang__) || defined(__GNUC__)
    #define GV_PRINTF_LIKE(formatIndex, firstArgument) \
        __attribute__((format(printf, formatIndex, firstArgument)))
#else
    #define GV_PRINTF_LIKE(formatIndex, firstArgument)
#endif
