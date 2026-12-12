// Recording a performance trace: from --perf-trace, or Performance > Record 10 s Trace into the
// logs folder. The profiler itself is common/Profiler.hpp; this starts, follows and saves it.

#include "app/App.hpp"

#include "common/TraceExport.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"

#include <ctime>

namespace gv::app {

namespace {

constexpr double kMenuTraceSeconds = 10.0;

/// "trace-2026-12-11-142530.json": a new file name for each trace.
auto NewTraceFileName() -> std::string
{
    const std::time_t now = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d-%H%M%S", std::localtime(&now));
    return std::string("trace-") + stamp + ".json";
}

} // namespace

void App::StartTraceFromOptions()
{
    if (m_options.perfTrace.empty())
        return;

    StartTrace(m_options.perfTrace, m_options.perfTraceSeconds);
}

void App::StartTrace(const std::filesystem::path& file, double seconds)
{
    m_traceFile = file;
    m_traceEnd.reset();

    if (seconds > 0.0)
    {
        const auto length = std::chrono::duration<double>(seconds);
        m_traceEnd = Clock::now() + std::chrono::duration_cast<Clock::duration>(length);
    }

    profiler::StartRecording();
    GV_LOG_INFO(kLogCategory, "recording a performance trace into %s", file.c_str());
}

void App::RecordTraceForTenSeconds()
{
    if (!m_traceFile.empty())
    {
        AddMessage("A performance trace is already recording.");
        return;
    }

    StartTrace(paths::LogsDir() / NewTraceFileName(), kMenuTraceSeconds);
    AddMessage("Recording a 10 second performance trace…");
}

void App::FollowTrace()
{
    profiler::FollowInstruments();
    m_editorGpu.Collect();

    const bool timeIsUp = m_traceEnd && Clock::now() >= *m_traceEnd;
    if (!timeIsUp)
        return;

    FinishTrace();
}

void App::FinishTrace()
{
    if (m_traceFile.empty())
        return;

    profiler::StopRecording();
    const std::string error = profiler::SaveTrace(m_traceFile);
    const std::string file = m_traceFile.string();
    m_traceFile.clear();
    m_traceEnd.reset();

    if (!error.empty())
        return AddMessage(error);

    AddMessage("Saved a performance trace to " + file + ". Open it at ui.perfetto.dev.");
}

} // namespace gv::app
