// Latency to the screen: when an input (mouse, keys) or a MIDI cut happened, and the modulation
// and audio a lane frame used, measured against when the window frame that showed them reaches
// the screen. The bookkeeping is metrics::LatencyLedger; this file feeds it and reports.

#include "app/App.hpp"

#include "common/Profiler.hpp"

namespace gv::app {

namespace {

/// How long an input's mark lasts in a trace: a tick mark to hang its arrow on.
constexpr std::uint64_t kInputMarkNs = 10'000;

/// Mouse, trackpad and key events: what a person does, not what the window or system reports.
auto IsInput(const SDL_Event& event) -> bool
{
    switch (event.type)
    {
        case SDL_MOUSEMOTION:
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
        case SDL_MOUSEWHEEL:
        case SDL_MULTIGESTURE:
        case SDL_KEYDOWN:
        case SDL_KEYUP:
        case SDL_TEXTINPUT:
            return true;
        default:
            return false;
    }
}

/// When `event` happened, on the profiler's clock. SDL stamps events in milliseconds since it
/// started; now on both clocks maps one onto the other.
auto EventTimeNs(const SDL_Event& event) -> std::uint64_t
{
    const std::uint64_t nowNs = profiler::NowNs();
    const std::uint64_t sdlNowMs = SDL_GetTicks64();
    const std::uint64_t ageMs =
        sdlNowMs > event.common.timestamp ? sdlNowMs - event.common.timestamp : 0;

    return nowNs - ageMs * 1'000'000;
}

} // namespace

void App::NoteInputEvent(const SDL_Event& event)
{
    if (!IsInput(event))
        return;

    const std::uint64_t atNs = EventTimeNs(event);
    const std::uint64_t flow = m_latency.NoteInput(atNs);

    if (flow == 0)
        return;

    TraceInputArrow(atNs, flow);
}

/// Marks the input on the trace's Input track, where its arrow to the frame that showed it starts.
void App::TraceInputArrow(std::uint64_t inputNs, std::uint64_t flow)
{
    if (!profiler::IsRecording())
        return;

    if (m_inputTrack == nullptr)
    {
        constexpr size_t kInputsKept = 4096;
        m_inputTrack = profiler::MakeTrack("Input", profiler::TrackKind::Thread, kInputsKept);
    }

    profiler::ZoneRecord mark{"Input: event", nullptr, inputNs, inputNs + kInputMarkNs};
    mark.flowOut = flow;
    profiler::RecordZone(m_inputTrack, mark);
}

void App::MeasureShownFrameLatency()
{
    const std::uint64_t shownAtNs = m_windowSwap.ShownAtNs();
    const metrics::LaneFrameTimes& lane = m_engine.PresentedFrameTimes();

    ReportShownLatencies(m_latency.NoteFrameShown(shownAtNs, lane));
}

void App::ReportShownLatencies(const metrics::ShownLatencies& shown)
{
    const auto addIfMeasured = [](metrics::Latency& latency, std::optional<double> ms) {
        if (ms)
            latency.Add(*ms);
    };

    addIfMeasured(m_inputLatency, shown.input);
    addIfMeasured(m_midiCutLatency, shown.midiCut);
    addIfMeasured(m_modulationLatency, shown.modulation);
    addIfMeasured(m_audioLatency, shown.audio);
    addIfMeasured(m_laneFrameAge, shown.laneFrameAge);

    m_engine.SetAudioLatency(m_audioLatency.RecentMedianMs()); // what Beat nodes fire early by

    metrics::CountEvent(metrics::Event::OutputFrameRepeated, shown.laneFramesRepeated);
    metrics::CountEvent(metrics::Event::OutputFrameSkipped, shown.laneFramesSkipped);

    TraceShownArrow(shown.inputFlow);
}

/// Ends the trace's arrow from an input on the frame that showed it, as it leaves for the screen.
void App::TraceShownArrow(std::uint64_t inputFlow)
{
    if (inputFlow == 0 || !profiler::IsRecording())
        return;

    const std::uint64_t nowNs = profiler::NowNs();
    profiler::ZoneRecord shownMark{"Input: shown", nullptr, nowNs, nowNs + kInputMarkNs};
    shownMark.flowIn = inputFlow;
    profiler::RecordZone(nullptr, shownMark);
}

} // namespace gv::app
