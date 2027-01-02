// The Mac side of the profiler's system interface: thread names for Instruments and the metrics'
// CPU per thread, and zones mirrored to os_signpost so Instruments records them.

#include "common/ProfilerSystem.hpp"

#include <os/log.h>
#include <os/signpost.h>
#include <pthread.h>

namespace gv::profiler {
namespace {

auto SignpostLog() -> os_log_t
{
    static const os_log_t log =
        os_log_create("com.zebra.visualizer", OS_LOG_CATEGORY_POINTS_OF_INTEREST);
    return log;
}

} // namespace

void NameThreadForSystem(const std::string& name)
{
    pthread_setname_np(name.c_str());
}

auto AreSignpostsOn() -> bool
{
    return os_signpost_enabled(SignpostLog());
}

void BeginSignpost(const void* zone, const char* name)
{
    const os_signpost_id_t id = os_signpost_id_make_with_pointer(SignpostLog(), zone);
    os_signpost_interval_begin(SignpostLog(), id, "Zone", "%{public}s", name);
}

void EndSignpost(const void* zone)
{
    const os_signpost_id_t id = os_signpost_id_make_with_pointer(SignpostLog(), zone);
    os_signpost_interval_end(SignpostLog(), id, "Zone");
}

} // namespace gv::profiler