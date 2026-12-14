// The metrics sampler: its own thread wakes once a second, reads the counters (Metrics.hpp) and
// the system (SystemStats.hpp), writes a JSON line to the --perf-metrics file and logs the perf
// line every few seconds. Started by the App at launch; costs no frame anything.

#pragma once

#include "common/metrics/MetricsSample.hpp"

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>

namespace gv::metrics {

struct SamplerSettings {
    double logEverySeconds{5.0};       //!< The perf line's period; 0 logs none.
    std::filesystem::path metricsFile; //!< One JSON line a second here; empty writes none.
};

class MetricsSampler
{
public:
    MetricsSampler() = default;
    ~MetricsSampler();

    MetricsSampler(const MetricsSampler&) = delete;
    auto operator=(const MetricsSampler&) -> MetricsSampler& = delete;

    void Start(SamplerSettings settings);
    void Stop();

    /// The newest perf-line window's sample (the smoke soak report logs from it).
    auto Latest() const -> MetricsSample;

private:
    using Clock = std::chrono::steady_clock;

    /// Counters gathered since a window began, and the thread times then.
    struct Window {
        Readings readings;
        std::vector<ThreadTime> threadsAtStart;
        Clock::time_point start{};
        GpuAverage gpu; //!< The GPU readings taken since the window began.
    };

    void RunSampling();
    void SampleOneSecond(const Readings& readings,
                         const std::vector<ThreadTime>& threads,
                         std::optional<double> gpuPercent);
    void LogWhenDue(Readings readings, const std::vector<ThreadTime>& threads);
    auto CloseWindow(Window& window, const std::vector<ThreadTime>& threads) -> MetricsSample;
    auto SecondsSinceStart() const -> double;

    SamplerSettings m_settings;
    std::ofstream m_file;
    std::thread m_thread;
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_stopping{false};

    Clock::time_point m_started{};
    Window m_second; //!< The metrics file's window.
    Window m_logged; //!< The perf line's window.
    MetricsSample m_latest;
};

} // namespace gv::metrics
