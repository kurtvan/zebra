// The Windows side of the memory footprint: the private memory this process has committed, in RAM
// or paged out - the closest Windows analog to Activity Monitor's "Memory".

#include "common/memory.hpp"

#include <windows.h>
#include <psapi.h>

namespace gv {

auto PhysicalFootprintBytes() -> uint64_t
{
    PROCESS_MEMORY_COUNTERS_EX counters{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(),
            reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters)))
        return 0;
    return static_cast<uint64_t>(counters.PrivateUsage);
}

} // namespace gv
