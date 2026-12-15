// The always-on counters every layer reports to, from any thread: live GL objects by type
// (GlObjects.hpp), gauges (cache sizes, GPU ms), events (engine syncs, missed refreshes),
// latencies (input to screen), frame streams (FrameClock.hpp) and the live scene's costliest
// nodes. MetricsSampler reads them all once a second with TakeReadings.

#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gv::metrics {

enum class GlObject
{
    Program,
    Shader,
    Texture,
    Framebuffer,
    Buffer,
    VertexArray,
    Query,
    Sync,
};
constexpr size_t kGlObjectKinds = 8;

/// Short plural name, as the perf line and the metrics file spell it ("programs").
auto GlObjectName(GlObject kind) -> const char*;

/// Counts GL objects our code made or deleted (through GlObjects.hpp).
void CountGlCreated(GlObject kind, int count);
void CountGlDeleted(GlObject kind, int count);

enum class Event
{
    EngineSync,          //!< The engine took a changed show (App::SyncEngine).
    RefreshMissedBusy,   //!< A refresh passed while the editor's frame was still working.
    RefreshMissedSwap,   //!< A refresh passed while the editor's swap was blocked.
    RefreshMissedWake,   //!< A refresh passed before the editor woke from its wait.
    OutputFrameRepeated, //!< The output showed the same lane frame again.
    OutputFrameSkipped,  //!< A lane frame was drawn but never shown.
};
constexpr size_t kEventKinds = 6;

/// Short name, as the metrics file spells it ("refresh_missed_busy").
auto EventName(Event event) -> const char*;

void CountEvent(Event event, int count = 1);

enum class GaugeKind
{
    CacheSize, //!< How many things a cache holds; reads as the newest value.
    GpuMs,     //!< GPU milliseconds a frame; reads as the average since the last reading.
};

struct GaugeSlot; // Metrics.cpp

/// One number a part of the app reports, e.g. a lane's shader cache size. Reported while the
/// gauge lives; give each a unique name ("lane 0 shaders").
class Gauge
{
public:
    Gauge(std::string name, GaugeKind kind);
    ~Gauge();

    Gauge(const Gauge&) = delete;
    auto operator=(const Gauge&) -> Gauge& = delete;

    void Set(double value);

private:
    std::shared_ptr<GaugeSlot> m_slot;
};

/// One node's cost a frame in ms, named for people ("Scene 3: Raymarch").
struct NodeCostReading {
    std::string name;
    double ms{0.0};
};

/// The live scene's costliest nodes, costliest first. Replaces the last report.
void ReportCostliestNodes(std::vector<NodeCostReading> nodes);

struct LatencyStream; // Metrics.cpp

constexpr size_t kRecentLatencies = 240; //!< 4 s of frames at 60 fps.

/// One kind of delay, measured again and again, e.g. "input" (an input event to the frame that
/// showed it on screen). Reported as p50 and p95 while it lives; give each a unique name.
class Latency
{
public:
    explicit Latency(std::string name);
    ~Latency();

    Latency(const Latency&) = delete;
    auto operator=(const Latency&) -> Latency& = delete;

    void Add(double milliseconds);

    /// The median of the last kRecentLatencies measurements (they're kept apart from what the
    /// sampler drains), for code that acts on the delay; nullopt before any.
    auto RecentMedianMs() const -> std::optional<double>;

private:
    std::shared_ptr<LatencyStream> m_stream;
};

/// One latency's measurements since the last reading.
struct LatencySamples {
    std::string name;
    std::vector<float> ms;
};

/// One stream's frames since the last reading.
struct FrameSamples {
    std::string name;
    std::vector<float> intervalsMs; //!< Time between one frame and the next.
    std::vector<float> busyMs;      //!< Of each interval, the time spent working, not waiting.
};

struct GaugeReading {
    std::string name;
    GaugeKind kind{GaugeKind::CacheSize};
    double value{0.0};
};

/// Everything counted since the last TakeReadings.
struct Readings {
    std::vector<FrameSamples> frames;
    std::vector<GaugeReading> gauges;
    std::vector<LatencySamples> latencies;
    std::array<long long, kGlObjectKinds> liveGlObjects{}; //!< Created minus deleted, ever.
    std::array<long long, kEventKinds> events{};           //!< Since the last reading.
    std::vector<NodeCostReading> costliestNodes;           //!< The newest report.
};

/// Drains the frame samples and event counts, and reads every gauge and GL count.
auto TakeReadings() -> Readings;

/// Adds `later` to `total`: frames and latencies appended by name, events summed, newer gauges
/// and counts.
void MergeReadings(Readings& total, Readings later);

} // namespace gv::metrics
