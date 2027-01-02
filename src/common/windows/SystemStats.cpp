// The Windows side of the metrics: each thread of this process with its CPU time and name, from the
// thread snapshot, GetThreadTimes and GetThreadDescription. GPU use is unknown here, so it stays empty.

#include "common/metrics/SystemStats.hpp"

#include <windows.h>
#include <tlhelp32.h>
#include <objbase.h>

#include <string>
#include <vector>

namespace gv::metrics {
namespace {

constexpr double kHundredNanosecondsPerSecond = 1.0e7;

// THREAD_QUERY_LIMITED_INFORMATION (0x0800): the least privilege that lets GetThreadTimes and
// GetThreadDescription read a thread. A constant here because WIN32_LEAN_AND_MEAN can leave the
// macro out of windows.h.
constexpr DWORD kThreadQueryLimitedInformation = 0x0800;

auto FileTimeToSeconds(const FILETIME& time) -> double
{
    ULARGE_INTEGER value{};
    value.LowPart = time.dwLowDateTime;
    value.HighPart = time.dwHighDateTime;
    return static_cast<double>(value.QuadPart) / kHundredNanosecondsPerSecond;
}

/// A thread's name from GetThreadDescription, empty when it has none or Windows is too old.
auto ThreadName(HANDLE thread) -> std::string
{
    PWSTR raw = nullptr;
    if (FAILED(GetThreadDescription(thread, &raw)) || raw == nullptr)
        return {};

    std::string name;
    const int width = WideCharToMultiByte(CP_UTF8, 0, raw, -1, nullptr, 0, nullptr, nullptr);
    if (width > 0)
    {
        name.resize(static_cast<size_t>(width));
        WideCharToMultiByte(CP_UTF8, 0, raw, -1, name.data(), width, nullptr, nullptr);
        name.pop_back(); // the terminating null WideCharToMultiByte counted
    }
    CoTaskMemFree(raw);
    return name;
}

/// One thread of this process: its id, CPU seconds and name, or nothing when it cannot be opened.
auto ReadThread(DWORD id) -> std::optional<ThreadTime>
{
    // OpenThread takes (access, inherit, id): the thread id goes last, not second.
    const HANDLE thread = OpenThread(kThreadQueryLimitedInformation, FALSE, id);
    if (thread == nullptr)
        return std::nullopt;

    FILETIME created{};
    FILETIME exited{};
    FILETIME kernel{};
    FILETIME user{};
    double cpuSeconds = 0.0;
    if (GetThreadTimes(thread, &created, &exited, &kernel, &user))
        cpuSeconds = FileTimeToSeconds(kernel) + FileTimeToSeconds(user);

    const std::string name = ThreadName(thread);
    CloseHandle(thread);
    return ThreadTime{static_cast<uint64_t>(id), name, cpuSeconds};
}

} // namespace

auto ReadThreadTimes() -> std::vector<ThreadTime>
{
    std::vector<ThreadTime> times;

    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return times;

    const DWORD self = GetCurrentProcessId();
    THREADENTRY32 entry{};
    entry.dwSize = sizeof(entry);

    if (Thread32First(snapshot, &entry))
    {
        do
        {
            if (entry.th32OwnerProcessID != self)
                continue;
            if (auto time = ReadThread(entry.th32ThreadID))
                times.push_back(*time);
        } while (Thread32Next(snapshot, &entry));
    }

    CloseHandle(snapshot);
    return times;
}

auto ReadGpuPercent() -> std::optional<double>
{
    return std::nullopt; // Unknown on Windows for now.
}

} // namespace gv::metrics
