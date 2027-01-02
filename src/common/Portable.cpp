// The process id, kept out of Portable.hpp so that header stays free of windows.h.

#include "common/Portable.hpp"

#if defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace gv {

auto ProcessId() -> int
{
#if defined(_WIN32)
    return static_cast<int>(GetCurrentProcessId());
#else
    return static_cast<int>(::getpid());
#endif
}

} // namespace gv
