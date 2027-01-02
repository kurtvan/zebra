// The Windows side of the memory footprint: the physical memory the process is using (its working
// set), the closest Windows analog to Activity Monitor's "Memory".

#include "common/memory.hpp"

#include <windows.h>
#include <psapi.h>

namespace gv {

auto PhysicalFootprintBytes() -> uint64_t
{
    PROCESS_MEMORY_COUNTERS counters{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
        return 0;
    return static_cast<uint64_t>(counters.WorkingSetSize);
}

} // namespace gv