// The counters behind Metrics.hpp and FrameClock.hpp: atomics for GL objects and events, and a
// small registry of gauges, latencies and frame streams, each behind its own mutex.

#include "common/metrics/Metrics.hpp"

#include "common/metrics/FrameClock.hpp"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <utility>

namespace gv::metrics {

struct GaugeSlot {
    std::string name;
    GaugeKind kind{GaugeKind::CacheSize};
    std::mutex mutex;
    double newest{0.0};
    double sum{0.0};
    int count{0};
};

struct FrameStream {
    std::string name;
    std::mutex mutex;
    std::vector<float> intervalsMs;
    std::vector<float> busyMs;
};

struct LatencyStream {
    std::string name;
    std::mutex mutex;
    std::vector<float> ms;
    std::vector<float> recent; //!< The last kRecentLatencies measurements, a ring; never drained.
    size_t nextRecent{0};
};

namespace {

std::array<std::atomic<long long>, kGlObjectKinds> g_liveGlObjects{};
std::array<std::atomic<long long>, kEventKinds> g_events{};

/// The gauges and frame streams alive now. Owners hold them too, so a reading never races a
/// destructor.
struct Registry {
    std::mutex mutex;
    std::vector<std::shared_ptr<GaugeSlot>> gauges;
    std::vector<std::shared_ptr<FrameStream>> streams;
    std::vector<NodeCostReading> costliestNodes;
    std::vector<std::shared_ptr<LatencyStream>> latencies;
};

auto TheRegistry() -> Registry&
{
    static Registry registry;
    return registry;
}

template<typename T>
void Unregister(std::vector<std::shared_ptr<T>>& list, const std::shared_ptr<T>& item)
{
    std::lock_guard<std::mutex> lock(TheRegistry().mutex);
    std::erase(list, item);
}

auto ReadGauge(GaugeSlot& slot) -> GaugeReading
{
    std::lock_guard<std::mutex> lock(slot.mutex);
    const bool averaged = slot.kind == GaugeKind::GpuMs && slot.count > 0;
    const double value = averaged ? slot.sum / slot.count : slot.newest;

    slot.sum = 0.0;
    slot.count = 0;
    return {slot.name, slot.kind, value};
}

auto DrainStream(FrameStream& stream) -> FrameSamples
{
    std::lock_guard<std::mutex> lock(stream.mutex);
    FrameSamples samples{stream.name, {}, {}};

    samples.intervalsMs.swap(stream.intervalsMs);
    samples.busyMs.swap(stream.busyMs);
    return samples;
}

auto DrainLatency(LatencyStream& stream) -> LatencySamples
{
    std::lock_guard<std::mutex> lock(stream.mutex);
    LatencySamples samples{stream.name, {}};

    samples.ms.swap(stream.ms);
    return samples;
}

void AppendLatency(std::vector<LatencySamples>& total, LatencySamples later)
{
    const auto sameName = [&](const LatencySamples& s) { return s.name == later.name; };
    const auto found = std::find_if(total.begin(), total.end(), sameName);

    if (found == total.end())
    {
        total.push_back(std::move(later));
        return;
    }

    found->ms.insert(found->ms.end(), later.ms.begin(), later.ms.end());
}

void AppendFrames(std::vector<FrameSamples>& total, FrameSamples later)
{
    const auto sameName = [&](const FrameSamples& s) { return s.name == later.name; };
    const auto found = std::find_if(total.begin(), total.end(), sameName);

    if (found == total.end())
    {
        total.push_back(std::move(later));
        return;
    }

    found->intervalsMs.insert(found->intervalsMs.end(), later.intervalsMs.begin(),
                              later.intervalsMs.end());
    found->busyMs.insert(found->busyMs.end(), later.busyMs.begin(), later.busyMs.end());
}

} // namespace

auto GlObjectName(GlObject kind) -> const char*
{
    static constexpr std::array<const char*, kGlObjectKinds> kNames = {
        "programs", "shaders",       "textures", "framebuffers",
        "buffers",  "vertex_arrays", "queries",  "syncs"};

    return kNames[static_cast<size_t>(kind)];
}

void CountGlCreated(GlObject kind, int count)
{
    g_liveGlObjects[static_cast<size_t>(kind)] += count;
}

void CountGlDeleted(GlObject kind, int count)
{
    g_liveGlObjects[static_cast<size_t>(kind)] -= count;
}

auto EventName(Event event) -> const char*
{
    static constexpr std::array<const char*, kEventKinds> kNames = {
        "engine_syncs",        "refresh_missed_busy",   "refresh_missed_swap",
        "refresh_missed_wake", "output_frame_repeated", "output_frame_skipped"};

    return kNames[static_cast<size_t>(event)];
}

void CountEvent(Event event, int count)
{
    if (count == 0)
        return;

    g_events[static_cast<size_t>(event)] += count;
}

Latency::Latency(std::string name)
    : m_stream(std::make_shared<LatencyStream>())
{
    m_stream->name = std::move(name);

    std::lock_guard<std::mutex> lock(TheRegistry().mutex);
    TheRegistry().latencies.push_back(m_stream);
}

Latency::~Latency()
{
    Unregister(TheRegistry().latencies, m_stream);
}

void Latency::Add(double milliseconds)
{
    std::lock_guard<std::mutex> lock(m_stream->mutex);
    LatencyStream& stream = *m_stream;
    const auto ms = static_cast<float>(milliseconds);

    stream.ms.push_back(ms);

    if (stream.recent.size() < kRecentLatencies)
    {
        stream.recent.push_back(ms);
        return;
    }

    stream.recent[stream.nextRecent] = ms;
    stream.nextRecent = (stream.nextRecent + 1) % kRecentLatencies;
}

auto Latency::RecentMedianMs() const -> std::optional<double>
{
    std::vector<float> recent;
    {
        std::lock_guard<std::mutex> lock(m_stream->mutex);
        recent = m_stream->recent;
    }

    if (recent.empty())
        return std::nullopt;

    const auto middle = recent.begin() + static_cast<std::ptrdiff_t>(recent.size() / 2);
    std::nth_element(recent.begin(), middle, recent.end());
    return *middle;
}

Gauge::Gauge(std::string name, GaugeKind kind)
    : m_slot(std::make_shared<GaugeSlot>())
{
    m_slot->name = std::move(name);
    m_slot->kind = kind;

    std::lock_guard<std::mutex> lock(TheRegistry().mutex);
    TheRegistry().gauges.push_back(m_slot);
}

Gauge::~Gauge()
{
    Unregister(TheRegistry().gauges, m_slot);
}

void Gauge::Set(double value)
{
    std::lock_guard<std::mutex> lock(m_slot->mutex);
    m_slot->newest = value;
    m_slot->sum += value;
    m_slot->count++;
}

FrameClock::FrameClock(std::string name)
    : m_stream(std::make_shared<FrameStream>())
{
    m_stream->name = std::move(name);

    std::lock_guard<std::mutex> lock(TheRegistry().mutex);
    TheRegistry().streams.push_back(m_stream);
}

FrameClock::~FrameClock()
{
    Unregister(TheRegistry().streams, m_stream);
}

void FrameClock::EndFrame(double busyMs)
{
    EndFrameShownAt(busyMs, std::chrono::steady_clock::now());
}

void FrameClock::EndFrameShownAt(double busyMs, std::chrono::steady_clock::time_point shownAt)
{
    const bool firstFrame = m_lastFrame.time_since_epoch().count() == 0;
    const auto last = std::exchange(m_lastFrame, shownAt);

    if (firstFrame)
        return;

    const double intervalMs = std::chrono::duration<double, std::milli>(shownAt - last).count();
    std::lock_guard<std::mutex> lock(m_stream->mutex);
    m_stream->intervalsMs.push_back(static_cast<float>(intervalMs));
    m_stream->busyMs.push_back(static_cast<float>(std::min(busyMs, intervalMs)));
}

void FrameClock::Pause()
{
    m_lastFrame = {};
}

void ReportCostliestNodes(std::vector<NodeCostReading> nodes)
{
    std::lock_guard<std::mutex> lock(TheRegistry().mutex);
    TheRegistry().costliestNodes = std::move(nodes);
}

auto TakeReadings() -> Readings
{
    Readings readings;
    std::lock_guard<std::mutex> lock(TheRegistry().mutex);

    for (const auto& stream : TheRegistry().streams)
        AppendFrames(readings.frames, DrainStream(*stream));

    for (const auto& gauge : TheRegistry().gauges)
        readings.gauges.push_back(ReadGauge(*gauge));

    for (const auto& latency : TheRegistry().latencies)
        AppendLatency(readings.latencies, DrainLatency(*latency));

    for (size_t i = 0; i < kGlObjectKinds; ++i)
        readings.liveGlObjects[i] = g_liveGlObjects[i].load();

    for (size_t i = 0; i < kEventKinds; ++i)
        readings.events[i] = g_events[i].exchange(0);

    readings.costliestNodes = TheRegistry().costliestNodes;
    return readings;
}

void MergeReadings(Readings& total, Readings later)
{
    for (auto& frames : later.frames)
        AppendFrames(total.frames, std::move(frames));

    for (auto& latency : later.latencies)
        AppendLatency(total.latencies, std::move(latency));

    for (size_t i = 0; i < kEventKinds; ++i)
        total.events[i] += later.events[i];

    total.gauges = std::move(later.gauges);
    total.liveGlObjects = later.liveGlObjects;
    total.costliestNodes = std::move(later.costliestNodes);
}

} // namespace gv::metrics
