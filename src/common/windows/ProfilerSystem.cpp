// The Windows side of the profiler's system interface: thread names for the tools that read them,
// and no signposts (Instruments is macOS-only).

#include "common/ProfilerSystem.hpp"

#include <windows.h>

namespace gv::profiler {

void NameThreadForSystem(const std::string& name)
{
    const int width = MultiByteToWideChar(CP_UTF8, 0, name.c_str(), -1, nullptr, 0);
    if (width <= 0)
        return;
    std::wstring wide(static_cast<size_t>(width), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, name.c_str(), -1, wide.data(), width);
    wide.pop_back(); // the terminating null MultiByteToWideChar counted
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
