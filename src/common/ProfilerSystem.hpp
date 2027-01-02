// The parts of the profiler that touch the system: naming the current thread for the OS's tools,
// and mirroring zones to os_signpost on the Mac. Windows and Linux name the thread and do nothing
// for signposts. P1.4 splits these out of Profiler.cpp so the common library builds everywhere.

#pragma once

#include <string>

namespace gv::profiler {

/// Names the current thread for the system's tools (Instruments, Activity Monitor, the metrics'
/// CPU per thread). Call it when the thread starts.
void NameThreadForSystem(const std::string& name);

/// Whether the system records signposts right now (Instruments on the Mac; always false elsewhere).
auto AreSignpostsOn() -> bool;

/// Opens an os_signpost interval for `zone`, named `name`. Nothing on Windows and Linux.
void BeginSignpost(const void* zone, const char* name);

/// Closes the os_signpost interval for `zone`. Nothing on Windows and Linux.
void EndSignpost(const void* zone);

} // namespace gv::profiler