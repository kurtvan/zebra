// The Windows side of the profiler's system interface: thread names for the tools that read them,
// and no signposts (Instruments is macOS-only).

#include "common/ProfilerSystem.hpp"

#include <windows.h>

namespace gv::profiler {

void NameThreadForSystem(const std::string& name)
{
    const std::wstring wide(name.begin(), name.end());
    SetThreadDescription(GetCurrentThread(), wide.c_str());
}

auto AreSignpostsOn() -> bool
{
    return false;
}

void BeginSignpost(const void* zone, const char* name)
{
}

void EndSignpost(const void* zone)
{
}

} // namespace gv::profiler