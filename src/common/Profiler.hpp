// Named stages ("zones") on every thread, kept only while a trace records, then saved as a
// Perfetto trace (TraceExport.hpp). Zones also show as os_signpost intervals in Instruments.
// No GL here: GpuTimer.hpp times GL work and records it on a GpuTrack.

#pragma once

#include "common/ZoneRing.hpp"

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gv::profiler {

/// Now, in nanoseconds on the profiler's clock (steady, shared by every thread).
auto NowNs() -> std::uint64_t;

namespace detail {
inline constexpr std::uint32_t kRecording = 1; //!< Zones go into the trace.
inline constexpr std::uint32_t kSignposts = 2; //!< Zones go to os_signpost (Instruments records).
extern std::atomic<std::uint32_t> g_outputs;
} // namespace detail

/// Where zones go right now: 0 when nobody listens, which is all a zone checks when tracing is off.
inline auto ActiveOutputs() -> std::uint32_t
{
    return detail::g_outputs.load(std::memory_order_relaxed);
}

/// Starts a new trace: zones that begin from now on are kept. Zones of an earlier trace are left
/// out of it.
void StartRecording();

/// Stops the trace. What it kept stays readable (SnapshotTracks) until the next StartRecording.
void StopRecording();

auto IsRecording() -> bool;

/// Mirrors zones to os_signpost while Instruments records them. Call about once a frame.
void FollowInstruments();

/// Names this thread: its track in a trace, e.g. "Lane 2", and the system thread name that
/// Instruments and the metrics' CPU per thread show. Call it when the thread starts.
void NameThisThread(std::string name);

/// A copy of `text` that lives for the whole run, for a zone's detail. Locks: only call it while
/// recording (Zone::Describe does).
auto Intern(std::string_view text) -> const char*;

enum class TrackKind
{
    Thread, //!< A thread's CPU zones.
    Gpu,    //!< A GL context's GPU zones.
};

/// One line in the trace. Lives for the whole run.
struct Track;

/// A track made ahead of time, for a writer that must never allocate or lock (an audio
/// callback), or for a GL context's GPU zones. Only one thread may record on it.
auto MakeTrack(std::string name, TrackKind kind, size_t capacity) -> Track*;

/// Adds a finished zone to `track`, or to this thread's own track when it's null.
void RecordZone(Track* track, const ZoneRecord& zone);

/// One named stage, from construction to the end of the scope: GV_ZONE("Lane: draw").
class Zone
{
public:
    explicit Zone(const char* name, Track* track = nullptr)
    {
        const std::uint32_t outputs = ActiveOutputs();

        if (outputs == 0)
            return;

        Begin(name, track, outputs);
    }

    ~Zone()
    {
        if (m_outputs != 0)
            End();
    }

    Zone(const Zone&) = delete;
    auto operator=(const Zone&) -> Zone& = delete;

    /// Adds a detail shown with the zone, e.g. the shader a step draws. Free when not recording.
    void Describe(std::string_view detail)
    {
        if ((m_outputs & detail::kRecording) != 0)
            m_detail = Intern(detail);
    }

    /// Adds a detail that already lives for the whole run (a literal, a node type's name).
    void DescribeLasting(const char* detail)
    {
        m_detail = detail;
    }

private:
    void Begin(const char* name, Track* track, std::uint32_t outputs);
    void End();

    const char* m_name{nullptr};
    const char* m_detail{nullptr};
    Track* m_track{nullptr};
    std::uint64_t m_startNs{0};
    std::uint32_t m_outputs{0};
};

/// Runs `step` inside a zone named `name`: one line for one stage in a list of steps.
template<typename Step>
void RunInZone(const char* name, Step&& step)
{
    Zone zone(name);
    step();
}

/// A GL context's GPU zones. GPU work runs in order, some time after it was sent: each zone is
/// placed when it was sent or when the one before it finished, whichever is later.
class GpuTrack
{
public:
    explicit GpuTrack(std::string name);

    /// Adds `name`, sent at `sentNs` (profiler clock), which took `durationNs` on the GPU.
    void Record(const char* name, std::uint64_t sentNs, std::uint64_t durationNs);

private:
    std::string m_name;
    Track* m_track{nullptr};
    std::uint64_t m_lastEndNs{0};
};

/// A copy of one track's zones in the current or last trace.
struct TrackSnapshot
{
    std::string name;
    TrackKind kind{TrackKind::Thread};
    int id{0};
    std::vector<ZoneRecord> zones;
};

/// Every track that recorded in the current or last trace, with its zones in that trace.
auto SnapshotTracks() -> std::vector<TrackSnapshot>;

/// When the current or last trace started, on the profiler's clock.
auto TraceStartNs() -> std::uint64_t;

} // namespace gv::profiler

#define GV_PROFILER_JOIN_INNER(a, b) a##b
#define GV_PROFILER_JOIN(a, b) GV_PROFILER_JOIN_INNER(a, b)

/// A zone named `name` (a string literal) until the end of the enclosing scope.
#define GV_ZONE(name) ::gv::profiler::Zone GV_PROFILER_JOIN(gvZone, __LINE__)(name)
