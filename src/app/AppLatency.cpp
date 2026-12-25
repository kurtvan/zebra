// Latency to the screen: when an input (mouse, keys) or a MIDI cut happened, and the modulation
// and audio a lane frame used, measured against when the window frame that showed them reaches
// the screen. The bookkeeping is metrics::LatencyLedger; this file feeds it and reports.

#include "app/App.hpp"

#include "common/Profiler.hpp"

namespace gv::app {

namespace {

/// How long an input's mark lasts in a trace: a tick mark to hang its arrow on.
constexpr std::uint64_t kInputMarkNs = 10'000;

void AddIfMeasured(metrics::Latency& latency, std::optional<double> ms)
{
    if (ms)
        latency.Add(*ms);
}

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
    const metrics::WindowFrameTimes window{m_windowSwap.ShownAtNs(), m_windowSwap.SwappedNs()};
    const metrics::LaneFrameTimes& lane = m_engine.PresentedFrameTimes();

    ReportShownLatencies(m_latency.NoteFrameShown(window, lane));
}

void App::ReportShownLatencies(const metrics::ShownLatencies& shown)
{
    AddIfMeasured(m_inputLatency, shown.input);
    AddIfMeasured(m_midiCutLatency, shown.midiCut);
    AddIfMeasured(m_modulationLatency, shown.modulation);
    AddIfMeasured(m_audioLatency, shown.audio);
    AddIfMeasured(m_laneFrameAge, shown.laneFrameAge);
    ReportAudioStages(shown.audioStages);

    m_engine.SetAudioLatency(m_audioLatency.RecentMedianMs()); // what Beat nodes fire early by

    if (!m_liveOutput.IsOpen()) // the output window counts its own
    {
        metrics::CountEvent(metrics::Event::OutputFrameRepeated, shown.laneFramesRepeated);
        metrics::CountEvent(metrics::Event::OutputFrameSkipped, shown.laneFramesSkipped);
    }

    const bool tracesInputArrow = shown.inputFlow != 0 && profiler::IsRecording();
    if (!tracesInputArrow)
        return;

    // The arrow from the input ends on the frame that showed it, as it leaves for the screen.
    const std::uint64_t nowNs = profiler::NowNs();
    profiler::ZoneRecord shownMark{"Input: shown", nullptr, nowNs, nowNs + kInputMarkNs};
    shownMark.flowIn = shown.inputFlow;
    profiler::RecordZone(nullptr, shownMark);
}

/// Only the stages of audio heard: a frame drawn with no audio has no audio latency to split.
void App::ReportAudioStages(const metrics::AudioStages& stages)
{
    if (!stages.audioToTick)
        return;

    AddIfMeasured(m_audioToTick, stages.audioToTick);
    AddIfMeasured(m_tickToLane, stages.tickToLane);
    AddIfMeasured(m_laneDraw, stages.laneDraw);
    AddIfMeasured(m_laneToOutput, stages.laneToOutput);
    AddIfMeasured(m_outputToSwap, stages.outputToSwap);
    AddIfMeasured(m_swapToScreen, stages.swapToScreen);
}

} // namespace gv::app
