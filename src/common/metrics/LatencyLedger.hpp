#pragma once

// Latency bookkeeping: how long from an input (mouse, keys), a MIDI cut, and the modulation and
// audio a lane frame used, to the window frame that showed them on screen. Pure, with times
// passed in on the profiler's clock; the App feeds it at every swap (AppLatency.cpp). Tested in
// tests/common/test_latency_ledger.cpp.

#include <cstdint>
#include <optional>

namespace gv::metrics {

/// When the things a lane frame shows happened, on the profiler's clock (0: not known).
struct LaneFrameTimes {
    long long tick{-1};           //!< The engine tick it was drawn for; -1: no lane frame.
    std::uint64_t scene{0};       //!< The scene instance that drew it.
    std::uint64_t modulatedNs{0}; //!< When the engine worked out its signals (its tick).
    std::uint64_t audioNs{0};     //!< When its newest input audio was captured.
    std::uint64_t publishedNs{0}; //!< When the lane finished drawing it.
};

/// What one shown window frame measured, in milliseconds. Empty where nothing new was shown.
struct ShownLatencies {
    std::optional<double> input;        //!< The oldest input since the last frame shown.
    std::optional<double> midiCut;      //!< A MIDI scene trigger to the new scene's first frame.
    std::optional<double> modulation;   //!< The new lane frame's signals.
    std::optional<double> audio;        //!< The new lane frame's newest input audio.
    std::optional<double> laneFrameAge; //!< The new lane frame, from when it was finished.
    int laneFramesRepeated{0};          //!< 1 when the lane frame shown is the last one again.
    int laneFramesSkipped{0};           //!< Engine ticks whose lane frame was never shown.
    std::uint64_t inputFlow{0};         //!< The trace arrow from the input, 0 if none.
};

/// Remembers inputs until a frame shows them, and measures each new lane frame once.
class LatencyLedger
{
public:
    /// An input at `atNs`. Only the oldest one not yet shown counts. Returns the id of the trace
    /// arrow that starts at it, or 0 when an older input is still waiting.
    auto NoteInput(std::uint64_t atNs) -> std::uint64_t
    {
        if (m_inputNs)
            return 0;

        m_inputNs = atNs;
        return ++m_lastFlow;
    }

    /// A MIDI scene trigger at `atNs`: measured when a frame of another scene is first shown.
    void NoteMidiCut(std::uint64_t atNs)
    {
        m_midiCutNs = atNs;
        m_sceneBeforeCut = m_shownScene;
    }

    /// A window frame reached the screen at `shownAtNs`, showing `lane` (tick -1: none).
    auto NoteFrameShown(std::uint64_t shownAtNs, const LaneFrameTimes& lane) -> ShownLatencies
    {
        ShownLatencies shown;
        MeasureInput(shownAtNs, shown);
        MeasureMidiCut(shownAtNs, lane, shown);
        MeasureLaneFrame(shownAtNs, lane, shown);
        return shown;
    }

private:
    /// A MIDI trigger that cuts to no other scene within this long is forgotten.
    static constexpr std::uint64_t kMidiCutGiveUpNs = 10'000'000'000;

    static auto MillisecondsBetween(std::uint64_t fromNs, std::uint64_t toNs)
        -> std::optional<double>
    {
        if (fromNs == 0 || toNs < fromNs)
            return std::nullopt;

        return static_cast<double>(toNs - fromNs) / 1e6;
    }

    void MeasureInput(std::uint64_t shownAtNs, ShownLatencies& shown)
    {
        if (!m_inputNs)
            return;

        shown.input = MillisecondsBetween(*m_inputNs, shownAtNs);
        shown.inputFlow = m_lastFlow;
        m_inputNs.reset();
    }

    void MeasureMidiCut(std::uint64_t shownAtNs, const LaneFrameTimes& lane, ShownLatencies& shown)
    {
        if (!m_midiCutNs)
            return;

        const bool newSceneShown = lane.tick >= 0 && lane.scene != m_sceneBeforeCut;
        const bool givenUp = shownAtNs > *m_midiCutNs + kMidiCutGiveUpNs;

        if (newSceneShown)
            shown.midiCut = MillisecondsBetween(*m_midiCutNs, shownAtNs);

        if (newSceneShown || givenUp)
            m_midiCutNs.reset();
    }

    void
    MeasureLaneFrame(std::uint64_t shownAtNs, const LaneFrameTimes& lane, ShownLatencies& shown)
    {
        if (lane.tick < 0)
            return;

        const bool sameFrame = lane.tick == m_shownTick;
        const bool ticksMissed = m_shownTick >= 0 && lane.tick > m_shownTick + 1;

        shown.laneFramesRepeated = sameFrame ? 1 : 0;
        shown.laneFramesSkipped = ticksMissed ? static_cast<int>(lane.tick - m_shownTick - 1) : 0;

        if (sameFrame)
            return;

        shown.modulation = MillisecondsBetween(lane.modulatedNs, shownAtNs);
        shown.audio = MillisecondsBetween(lane.audioNs, shownAtNs);
        shown.laneFrameAge = MillisecondsBetween(lane.publishedNs, shownAtNs);
        m_shownTick = lane.tick;
        m_shownScene = lane.scene;
    }

    std::optional<std::uint64_t> m_inputNs;
    std::optional<std::uint64_t> m_midiCutNs;
    std::uint64_t m_sceneBeforeCut{0};
    std::uint64_t m_shownScene{0};
    long long m_shownTick{-1};
    std::uint64_t m_lastFlow{0};
};

} // namespace gv::metrics
