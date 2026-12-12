// The profiler's tracks: one per thread that records a zone, made on its first zone, plus those
// made ahead of time (audio callbacks, GPU contexts). Also mirrors zones to os_signpost.

#include "common/Profiler.hpp"

#include <os/signpost.h>
#include <pthread.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <mutex>
#include <set>

namespace gv::profiler {

namespace detail {
std::atomic<std::uint32_t> g_outputs{0};
} // namespace detail

struct Track
{
    Track(std::string trackName, TrackKind trackKind, int trackId, size_t capacity)
        : name(std::move(trackName))
        , kind(trackKind)
        , id(trackId)
        , ring(capacity)
    {
    }

    std::string name; //!< Guarded by the registry's mutex (a thread may rename itself).
    TrackKind kind;
    int id;
    ZoneRing ring;
};

namespace {

constexpr size_t kThreadZones = size_t{1} << 17; //!< 4 MB a thread: about 10 s of a busy editor.

/// Every track ever made, and the strings Intern keeps.
struct Registry
{
    std::mutex mutex;
    std::vector<std::unique_ptr<Track>> tracks;
    std::set<std::string, std::less<>> strings;
    std::atomic<std::uint64_t> startNs{0};
    std::atomic<std::uint64_t> stopNs{0}; //!< 0 while recording.
};

auto TheRegistry() -> Registry&
{
    static Registry registry;
    return registry;
}

thread_local Track* t_track = nullptr;
thread_local std::string t_name;

auto SignpostLog() -> os_log_t
{
    static const os_log_t log =
        os_log_create("com.zebra.visualizer", OS_LOG_CATEGORY_POINTS_OF_INTEREST);
    return log;
}

auto DefaultThreadName() -> std::string
{
    return "Thread " + std::to_string(TheRegistry().tracks.size() + 1);
}

/// This thread's own track, made on its first zone.
auto ThisThreadsTrack() -> Track*
{
    if (t_track != nullptr)
        return t_track;

    Registry& registry = TheRegistry();
    std::lock_guard<std::mutex> lock(registry.mutex);

    const std::string name = t_name.empty() ? DefaultThreadName() : t_name;
    const int id = static_cast<int>(registry.tracks.size()) + 1;
    registry.tracks.push_back(std::make_unique<Track>(name, TrackKind::Thread, id, kThreadZones));
    t_track = registry.tracks.back().get();
    return t_track;
}

void SetOutput(std::uint32_t output, bool on)
{
    if (on)
        detail::g_outputs.fetch_or(output, std::memory_order_relaxed);
    else
        detail::g_outputs.fetch_and(~output, std::memory_order_relaxed);
}

auto IsInTrace(const ZoneRecord& zone, std::uint64_t startNs, std::uint64_t stopNs) -> bool
{
    const bool afterStart = zone.startNs >= startNs;
    const bool beforeStop = stopNs == 0 || zone.startNs <= stopNs;
    return afterStart && beforeStop;
}

auto SnapshotTrack(const Track& track, std::uint64_t startNs, std::uint64_t stopNs)
    -> TrackSnapshot
{
    TrackSnapshot snapshot{track.name, track.kind, track.id, {}};

    for (const ZoneRecord& zone : track.ring.Copy())
    {
        if (IsInTrace(zone, startNs, stopNs))
            snapshot.zones.push_back(zone);
    }

    return snapshot;
}

} // namespace

auto NowNs() -> std::uint64_t
{
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<std::uint64_t>(std::chrono::nanoseconds(now).count());
}

void StartRecording()
{
    Registry& registry = TheRegistry();
    registry.stopNs = 0;
    registry.startNs = NowNs();
    SetOutput(detail::kRecording, true);
}

void StopRecording()
{
    if (!IsRecording())
        return;

    SetOutput(detail::kRecording, false);
    TheRegistry().stopNs = NowNs();
}

auto IsRecording() -> bool
{
    return (ActiveOutputs() & detail::kRecording) != 0;
}

void FollowInstruments()
{
    SetOutput(detail::kSignposts, os_signpost_enabled(SignpostLog()));
}

void NameThisThread(std::string name)
{
    pthread_setname_np(name.c_str()); // for Instruments and the metrics' CPU per thread
    t_name = std::move(name);

    if (t_track == nullptr)
        return;

    std::lock_guard<std::mutex> lock(TheRegistry().mutex);
    t_track->name = t_name;
}

auto Intern(std::string_view text) -> const char*
{
    Registry& registry = TheRegistry();
    std::lock_guard<std::mutex> lock(registry.mutex);

    const auto found = registry.strings.find(text);
    if (found != registry.strings.end())
        return found->c_str();

    return registry.strings.emplace(text).first->c_str();
}

auto MakeTrack(std::string name, TrackKind kind, size_t capacity) -> Track*
{
    Registry& registry = TheRegistry();
    std::lock_guard<std::mutex> lock(registry.mutex);

    const int id = static_cast<int>(registry.tracks.size()) + 1;
    registry.tracks.push_back(std::make_unique<Track>(std::move(name), kind, id, capacity));
    return registry.tracks.back().get();
}

void RecordZone(Track* track, const ZoneRecord& zone)
{
    Track* target = track != nullptr ? track : ThisThreadsTrack();
    target->ring.Push(zone);
}

void Zone::Begin(const char* name, Track* track, std::uint32_t outputs)
{
    m_name = name;
    m_track = track;
    m_outputs = outputs;
    m_startNs = NowNs();

    if ((outputs & detail::kSignposts) == 0)
        return;

    const os_signpost_id_t id = os_signpost_id_make_with_pointer(SignpostLog(), this);
    os_signpost_interval_begin(SignpostLog(), id, "Zone", "%{public}s", name);
}

void Zone::End()
{
    const std::uint64_t endNs = NowNs();

    if ((m_outputs & detail::kSignposts) != 0)
    {
        const os_signpost_id_t id = os_signpost_id_make_with_pointer(SignpostLog(), this);
        os_signpost_interval_end(SignpostLog(), id, "Zone");
    }

    // A zone that began before the trace stopped still ends in it.
    if ((m_outputs & detail::kRecording) != 0)
        RecordZone(m_track, {m_name, m_detail, m_startNs, endNs});
}

GpuTrack::GpuTrack(std::string name)
    : m_name(std::move(name))
{
}

void GpuTrack::Record(const char* name, std::uint64_t sentNs, std::uint64_t durationNs)
{
    if (!IsRecording())
        return;

    if (m_track == nullptr)
        m_track = MakeTrack(m_name, TrackKind::Gpu, kThreadZones / 4);

    const std::uint64_t startNs = std::max(sentNs, m_lastEndNs);
    m_lastEndNs = startNs + durationNs;
    m_track->ring.Push({name, nullptr, startNs, m_lastEndNs});
}

auto SnapshotTracks() -> std::vector<TrackSnapshot>
{
    Registry& registry = TheRegistry();
    std::lock_guard<std::mutex> lock(registry.mutex);

    const std::uint64_t startNs = registry.startNs;
    const std::uint64_t stopNs = registry.stopNs;
    std::vector<TrackSnapshot> snapshots;

    for (const auto& track : registry.tracks)
    {
        TrackSnapshot snapshot = SnapshotTrack(*track, startNs, stopNs);
        if (!snapshot.zones.empty())
            snapshots.push_back(std::move(snapshot));
    }

    return snapshots;
}

auto TraceStartNs() -> std::uint64_t
{
    return TheRegistry().startNs;
}

} // namespace gv::profiler
