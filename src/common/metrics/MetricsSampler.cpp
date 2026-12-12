// The metrics sampler's thread: once a second it reads the counters and the system, writes the
// metrics file's line and, every few seconds, logs the perf line.

#include "common/metrics/MetricsSampler.hpp"

#include "common/Profiler.hpp"
#include "common/log.hpp"
#include "common/memory.hpp"

namespace gv::metrics {

namespace {

constexpr const char* kLogCategory = "perf";
constexpr auto kSamplePeriod = std::chrono::seconds(1);
constexpr double kBytesPerMb = 1024.0 * 1024.0;

} // namespace

MetricsSampler::~MetricsSampler()
{
    Stop();
}

void MetricsSampler::Start(SamplerSettings settings)
{
    m_settings = std::move(settings);

    if (!m_settings.metricsFile.empty())
        m_file.open(m_settings.metricsFile, std::ios::out | std::ios::trunc);

    if (!m_settings.metricsFile.empty() && !m_file)
    {
        GV_LOG_WARN(kLogCategory, "could not write the metrics file %s",
                    m_settings.metricsFile.string().c_str());
    }

    m_started = Clock::now();
    const auto threads = ReadThreadTimes();
    TakeReadings(); // start counting events from now
    m_second = {{}, threads, m_started};
    m_logged = {{}, threads, m_started};
    m_thread = std::thread([this] { RunSampling(); });
}

void MetricsSampler::Stop()
{
    if (!m_thread.joinable())
        return;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stopping = true;
    }

    m_wake.notify_all();
    m_thread.join();
}

auto MetricsSampler::Latest() const -> MetricsSample
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_latest;
}

void MetricsSampler::RunSampling()
{
    profiler::NameThisThread("Metrics sampler");
    auto next = m_started + kSamplePeriod;

    while (true)
    {
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            const bool stopping = m_wake.wait_until(lock, next, [&] { return m_stopping; });

            if (stopping)
                return;
        }

        next += kSamplePeriod;
        const auto threads = ReadThreadTimes();
        Readings readings = TakeReadings();
        const auto gpuPercent = ReadGpuPercent();

        m_logged.gpu.Add(gpuPercent);
        SampleOneSecond(readings, threads, gpuPercent);
        LogWhenDue(std::move(readings), threads);
    }
}

void MetricsSampler::SampleOneSecond(const Readings& readings,
                                     const std::vector<ThreadTime>& threads,
                                     std::optional<double> gpuPercent)
{
    if (!m_file)
        return;

    m_second.readings = readings;
    m_second.gpu.Add(gpuPercent);
    const MetricsSample sample = CloseWindow(m_second, threads);

    m_file << FormatJsonLine(sample) << '\n';
    m_file.flush();
}

void MetricsSampler::LogWhenDue(Readings readings, const std::vector<ThreadTime>& threads)
{
    MergeReadings(m_logged.readings, std::move(readings));

    const double windowSeconds =
        std::chrono::duration<double>(Clock::now() - m_logged.start).count();
    const bool due =
        m_settings.logEverySeconds > 0.0 && windowSeconds >= m_settings.logEverySeconds - 0.5;

    if (!due)
        return;

    const MetricsSample sample = CloseWindow(m_logged, threads);
    GV_LOG_INFO(kLogCategory, "%s", FormatPerfLine(sample).c_str());

    std::lock_guard<std::mutex> lock(m_mutex);
    m_latest = sample;
}

/// The window's sample, then a fresh window starting now.
auto MetricsSampler::CloseWindow(Window& window, const std::vector<ThreadTime>& threads)
    -> MetricsSample
{
    const auto now = Clock::now();
    const double seconds = std::chrono::duration<double>(now - window.start).count();

    SystemReading system;
    system.gpuPercent = window.gpu.Mean();
    system.threads = CpuByThreadName(window.threadsAtStart, threads, seconds);
    system.memoryMb = static_cast<double>(PhysicalFootprintBytes()) / kBytesPerMb;

    MetricsSample sample =
        BuildSample(window.readings, std::move(system), SecondsSinceStart(), seconds);
    window = {{}, threads, now};
    return sample;
}

auto MetricsSampler::SecondsSinceStart() const -> double
{
    return std::chrono::duration<double>(Clock::now() - m_started).count();
}

} // namespace gv::metrics
