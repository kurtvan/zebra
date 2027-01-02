// The Linux side of the memory footprint: the resident set size from /proc/self/status (VmRSS),
// reported in kilobytes, as bytes.

#include "common/memory.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace gv {

auto PhysicalFootprintBytes() -> uint64_t
{
    std::FILE* status = std::fopen("/proc/self/status", "r");
    if (status == nullptr)
        return 0;

    char line[256];
    uint64_t residentKb = 0;
    while (std::fgets(line, sizeof(line), status) != nullptr)
    {
        if (std::strncmp(line, "VmRSS:", 6) == 0)
        {
            unsigned long long kilobytes = 0;
            if (std::sscanf(line, "VmRSS: %llu kB", &kilobytes) == 1)
                residentKb = kilobytes;
            break;
        }
    }
    std::fclose(status);
    return residentKb * 1024;
}

} // namespace gv