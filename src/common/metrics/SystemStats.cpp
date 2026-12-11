// What macOS tells the metrics: thread names and CPU times from Mach, overall GPU use from IOKit's
// IOAccelerator "PerformanceStatistics" (no root needed), and the per-name CPU sums.

#include "common/metrics/SystemStats.hpp"

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <mach/mach.h>
#include <pthread.h>

#include <algorithm>
#include <map>

namespace gv::metrics {

namespace {

constexpr double kNanosecondsPerSecond = 1.0e9;

/// One Mach thread's name, id and CPU time, or nothing if it has gone.
auto ReadThreadTime(thread_act_t thread) -> std::optional<ThreadTime>
{
    thread_extended_info_data_t extended{};
    mach_msg_type_number_t extendedCount = THREAD_EXTENDED_INFO_COUNT;
    const auto extendedRead = thread_info(
        thread, THREAD_EXTENDED_INFO, reinterpret_cast<thread_info_t>(&extended), &extendedCount);

    thread_identifier_info_data_t identifier{};
    mach_msg_type_number_t identifierCount = THREAD_IDENTIFIER_INFO_COUNT;
    const auto identifierRead =
        thread_info(thread, THREAD_IDENTIFIER_INFO, reinterpret_cast<thread_info_t>(&identifier),
                    &identifierCount);

    if (extendedRead != KERN_SUCCESS || identifierRead != KERN_SUCCESS)
        return std::nullopt;

    const double nanoseconds =
        static_cast<double>(extended.pth_user_time + extended.pth_system_time);
    return ThreadTime{identifier.thread_id, extended.pth_name, nanoseconds / kNanosecondsPerSecond};
}

/// "Device Utilization %" from one accelerator's statistics, if it reports it.
auto ReadDeviceUtilisation(io_registry_entry_t accelerator) -> std::optional<double>
{
    CFTypeRef statistics = IORegistryEntryCreateCFProperty(
        accelerator, CFSTR("PerformanceStatistics"), kCFAllocatorDefault, 0);

    if (statistics == nullptr)
        return std::nullopt;

    std::optional<double> percent;
    const bool isDictionary = CFGetTypeID(statistics) == CFDictionaryGetTypeID();
    const void* value = isDictionary
                            ? CFDictionaryGetValue(static_cast<CFDictionaryRef>(statistics),
                                                   CFSTR("Device Utilization %"))
                            : nullptr;
    const bool isNumber = value != nullptr && CFGetTypeID(value) == CFNumberGetTypeID();
    long long number = 0;

    if (isNumber &&
        CFNumberGetValue(static_cast<CFNumberRef>(value), kCFNumberLongLongType, &number))
        percent = static_cast<double>(number);

    CFRelease(statistics);
    return percent;
}

} // namespace

void NameThisThread(const std::string& name)
{
    pthread_setname_np(name.c_str());
}

auto ReadThreadTimes() -> std::vector<ThreadTime>
{
    thread_act_array_t threads = nullptr;
    mach_msg_type_number_t count = 0;

    if (task_threads(mach_task_self(), &threads, &count) != KERN_SUCCESS)
        return {};

    std::vector<ThreadTime> times;

    for (mach_msg_type_number_t i = 0; i < count; ++i)
    {
        const auto time = ReadThreadTime(threads[i]);

        if (time)
            times.push_back(*time);

        mach_port_deallocate(mach_task_self(), threads[i]);
    }

    vm_deallocate(mach_task_self(), reinterpret_cast<vm_address_t>(threads),
                  count * sizeof(thread_act_t));
    return times;
}

auto ReadGpuPercent() -> std::optional<double>
{
    io_iterator_t accelerators = 0;
    const auto found = IOServiceGetMatchingServices(
        MACH_PORT_NULL, IOServiceMatching("IOAccelerator"), &accelerators);

    if (found != KERN_SUCCESS)
        return std::nullopt;

    // The busiest GPU, on a Mac with more than one.
    std::optional<double> busiest;

    for (io_object_t gpu = IOIteratorNext(accelerators); gpu != 0;
         gpu = IOIteratorNext(accelerators))
    {
        const auto percent = ReadDeviceUtilisation(gpu);
        IOObjectRelease(gpu);

        if (percent)
            busiest = std::max(busiest.value_or(0.0), *percent);
    }

    IOObjectRelease(accelerators);
    return busiest;
}

auto CpuByThreadName(const std::vector<ThreadTime>& before,
                     const std::vector<ThreadTime>& after,
                     double seconds) -> std::vector<ThreadCpu>
{
    if (seconds <= 0.0)
        return {};

    std::map<uint64_t, double> earlier;
    for (const auto& thread : before)
        earlier[thread.id] = thread.cpuSeconds;

    std::map<std::string, double> byName;
    for (const auto& thread : after)
    {
        const auto previous = earlier.find(thread.id);
        const double start = previous != earlier.end() ? previous->second : 0.0;
        const std::string name = thread.name.empty() ? "unnamed" : thread.name;

        byName[name] += std::max(0.0, thread.cpuSeconds - start);
    }

    std::vector<ThreadCpu> cpu;
    for (const auto& [name, cpuSeconds] : byName)
        cpu.push_back({name, 100.0 * cpuSeconds / seconds});

    std::sort(cpu.begin(), cpu.end(),
              [](const ThreadCpu& a, const ThreadCpu& b) { return a.percent > b.percent; });
    return cpu;
}

} // namespace gv::metrics
