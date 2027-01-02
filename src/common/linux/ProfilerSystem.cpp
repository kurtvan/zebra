// The Linux side of the profiler's system interface: thread names for the tools that read them
// (cut to the 15 characters pthread_setname_np allows), and no signposts.

#include "common/ProfilerSystem.hpp"

#include <pthread.h>

namespace gv::profiler {

void NameThreadForSystem(const std::string& name)
{
    const std::string cut = name.substr(0, 15);
    pthread_setname_np(pthread_self(), cut.c_str());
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