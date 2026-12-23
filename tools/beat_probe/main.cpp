// beat_probe: runs the Beat node's tracker (engine/BeatTracker) over an audio file or a built-in
// synthetic song, a 60th of a second at a time as the engine does, and prints what it hears: the
// level, the onsets, its tempo guesses and how sure they are, when it locks, and for a demo how far
// its beats fall from the music's.
//   beat_probe FILE [--gain DB] [--onsets]      any file Core Audio reads (WAV, AIFF, MP3, M4A...)
//   beat_probe --demo NAME [SECONDS] [--bpm BPM] [--gain DB] [--onsets]
//       NAME: four-on-the-floor, breakbeat, half-time, quiet, trance, eurodance or
//       trance-breakdown (its own 87 s); --bpm plays it at another tempo
// --gain turns the audio up or down first (-20: 20 dB quieter), as the app's input gain does.
// --device-buffer FRAMES [--fps FPS] [--fill-silence] feeds it as the app hears a live input that
// hands over FRAMES at a time, ticking FPS times a second; --fill-silence fills a tick that finds
// nothing with silence, as the app once did.

#include "SyntheticMusic.hpp"
#include "engine/BeatTracker.hpp"
#include "io/AudioFile.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr int kRate = 48000;
constexpr size_t kTickFrames = kRate / 60;
constexpr double kReportEvery = 1.0; //!< Seconds between summary lines.

struct ProbeOptions {
    std::string file;
    std::string demo;
    double demoSeconds{30.0};
    double demoBpm{0.0}; //!< 0: the demo's own tempo.
    double gainDb{0.0};
    bool printOnsets{false};
    /// Feeds the audio as the app hears a device handing over this many frames at a time (0: a
    /// 60th of a second per tick, evenly).
    size_t deviceFrames{0};
    double fps{60.0}; //!< With deviceFrames: the app's ticks a second.
    /// With deviceFrames: a tick that finds nothing hears a 60th of a second of silence, as the app
    /// did before it waited for the input instead.
    bool fillSilence{false};
};

/// Reads the command line into `options`; false unless it names a file or a demo, not both.
auto ReadOptions(int argc, char* argv[], ProbeOptions& options) -> bool
{
    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        const bool hasNext = i + 1 < argc;
        const bool isNumber = std::isdigit(static_cast<unsigned char>(arg[0])) != 0;
        const bool isDemoSeconds = !options.demo.empty() && options.file.empty() && isNumber;

        if (arg == "--onsets")
            options.printOnsets = true;
        else if (arg == "--demo" && hasNext)
            options.demo = argv[++i];
        else if (arg == "--gain" && hasNext)
            options.gainDb = std::stod(argv[++i]);
        else if (arg == "--device-buffer" && hasNext)
            options.deviceFrames = std::stoul(argv[++i]);
        else if (arg == "--fill-silence")
            options.fillSilence = true;
        else if (arg == "--fps" && hasNext)
            options.fps = std::stod(argv[++i]);
        else if (arg == "--bpm" && hasNext)
            options.demoBpm = std::stod(argv[++i]);
        else if (isDemoSeconds)
            options.demoSeconds = std::stod(arg);
        else
            options.file = arg;
    }

    return options.file.empty() != options.demo.empty();
}

/// The demo song `options` names, with its beats: a groove repeated, or trance with a breakdown
/// (its own length); empty (with a message printed) if none is called that.
auto PlayDemo(const ProbeOptions& options) -> gv::test::SyntheticSong
{
    const bool breakdown = options.demo == "trance-breakdown";
    gv::test::Groove groove = gv::test::Trance();

    if (!breakdown && !gv::test::GrooveNamed(options.demo, groove))
    {
        std::fprintf(stderr, "beat_probe: no demo called %s\n", options.demo.c_str());
        return {};
    }

    if (options.demoBpm > 0.0)
        groove.bpm = options.demoBpm;

    std::printf("demo %s at %.1f BPM\n", options.demo.c_str(), groove.bpm);

    if (breakdown)
        return gv::test::TranceWithBreakdown(groove.bpm);

    return gv::test::PlayGroove(groove, options.demoSeconds);
}

/// The audio to probe, from the file or the demo (with its beats); empty (with a message printed)
/// if none.
auto LoadAudio(const ProbeOptions& options) -> gv::test::SyntheticSong
{
    if (options.file.empty())
        return PlayDemo(options);

    auto decoded = gv::io::DecodeAudioFile(options.file, kRate);

    if (!decoded.error.empty())
        std::fprintf(stderr, "beat_probe: %s\n", decoded.error.c_str());

    return {std::move(decoded.stereo), {}, {}};
}

/// The level of `stereo` in dB below full scale: its RMS and its peak.
void PrintLevel(std::span<const float> stereo)
{
    double sum = 0.0;
    float peak = 0.f;

    for (float sample : stereo)
    {
        sum += static_cast<double>(sample) * sample;
        peak = std::max(peak, std::abs(sample));
    }

    const double rms = std::sqrt(sum / std::max<size_t>(1, stereo.size()));
    std::printf("level: RMS %.1f dBFS, peak %.1f dBFS, %.1f s\n", 20.0 * std::log10(rms + 1e-12),
                20.0 * std::log10(peak + 1e-12), static_cast<double>(stereo.size()) / 2 / kRate);
}

/// Follows the tracker tick by tick, printing what changed.
class Probe
{
public:
    Probe(bool printOnsets, std::vector<double> beats)
        : m_printOnsets(printOnsets)
        , m_beats(std::move(beats))
    {
    }

    void ListenToTick(std::span<const float> tick)
    {
        m_tracker.Listen(tick, kRate);
        const double now = m_tracker.SecondsHeard();
        const auto insight = m_tracker.Inspect();
        const auto state = m_tracker.StateAhead(0.0);

        PrintNewOnsets(insight);
        PrintLockChange(state, now);
        MeasureBeatError(state, now);
        m_lockedSeconds += state.locked ? static_cast<double>(tick.size()) / 2 / kRate : 0.0;

        if (now < m_nextReport)
            return;

        m_nextReport += kReportEvery;
        PrintSummaryLine(insight, state, now);
    }

    void PrintTotals() const
    {
        const double heard = m_tracker.SecondsHeard();
        std::printf("first lock: %s; locked %.0f%% of %.1f s; %d onsets (%.1f a second)\n",
                    m_firstLock < 0.0 ? "never" : (std::to_string(m_firstLock) + " s").c_str(),
                    100.0 * m_lockedSeconds / std::max(heard, 1e-9), heard, m_onsetsSeen,
                    m_onsetsSeen / std::max(heard, 1e-9));

        if (m_beatsMeasured == 0)
            return;

        std::printf("locked beats after 8 s: %d, off the music's beats by %.1f ms on average, "
                    "%.1f ms at worst\n",
                    m_beatsMeasured, 1000.0 * m_totalError / m_beatsMeasured,
                    1000.0 * m_worstError);
    }

private:
    void PrintNewOnsets(const gv::engine::BeatInsight& insight)
    {
        const int fresh = insight.onsetsHeard - m_onsetsSeen;
        m_onsetsSeen = insight.onsetsHeard;
        m_onsetsSinceReport += fresh;

        if (!m_printOnsets)
            return;

        const int shown = std::min(fresh, static_cast<int>(insight.onsets.size()));
        for (int i = static_cast<int>(insight.onsets.size()) - shown;
             i < static_cast<int>(insight.onsets.size()); ++i)
            std::printf("  onset %.3f\n", insight.onsets[static_cast<size_t>(i)]);
    }

    void PrintLockChange(const gv::engine::BeatState& state, double now)
    {
        if (state.locked == m_wasLocked)
            return;

        m_wasLocked = state.locked;

        if (state.locked && m_firstLock < 0.0)
            m_firstLock = now;

        std::printf("%7.2f s  %s at %.1f BPM\n", now, state.locked ? "LOCKED" : "UNLOCKED",
                    state.bpm);
    }

    /// A demo's beats: how far each new locked beat after 8 s falls from the nearest real one.
    void MeasureBeatError(const gv::engine::BeatState& state, double now)
    {
        const bool newBeat = state.secondsSinceBeat < m_lastSinceBeat;
        m_lastSinceBeat = state.secondsSinceBeat;

        if (!newBeat || !state.locked || now < 8.0 || m_beats.empty())
            return;

        const double fell = now - state.secondsSinceBeat;
        double nearest = 1e9;

        for (double beat : m_beats)
            nearest = std::min(nearest, std::abs(beat - fell));

        m_totalError += nearest;
        m_worstError = std::max(m_worstError, nearest);
        ++m_beatsMeasured;
    }

    void PrintSummaryLine(const gv::engine::BeatInsight& insight,
                          const gv::engine::BeatState& state,
                          double now)
    {
        const double guessBeat = insight.guess.beatSeconds;
        const double guessBpm = guessBeat > 0.0 ? 60.0 / guessBeat : 0.0;
        std::printf("%7.2f s  guess %6.1f BPM  sure %3.0f%%  onsets %2d  %s %.1f BPM\n", now,
                    guessBpm, 100.0 * insight.guess.confidence, m_onsetsSinceReport,
                    state.locked ? "locked" : "free  ", state.bpm);
        m_onsetsSinceReport = 0;
    }

    gv::engine::BeatTracker m_tracker;
    bool m_printOnsets{false};
    std::vector<double> m_beats; //!< A demo's beats (seconds); empty for a file.
    double m_lastSinceBeat{0.0};
    double m_totalError{0.0};
    double m_worstError{0.0};
    int m_beatsMeasured{0};
    bool m_wasLocked{false};
    double m_firstLock{-1.0};
    double m_lockedSeconds{0.0};
    double m_nextReport{kReportEvery};
    int m_onsetsSeen{0};
    int m_onsetsSinceReport{0};
};

/// Feeds `stereo` a 60th of a second per tick.
void FeedEvenTicks(Probe& probe, std::span<const float> stereo)
{
    for (size_t at = 0; at < stereo.size(); at += kTickFrames * 2)
    {
        const size_t count = std::min(kTickFrames * 2, stereo.size() - at);
        probe.ListenToTick(stereo.subspan(at, count));
    }
}

/// Feeds `stereo` as the app hears a live input: the device hands over `deviceFrames` at a time,
/// and each tick (`fps` a second, a little early or late at random) takes all that has arrived.
/// A tick that finds nothing hears nothing, or with `fillSilence` a 60th of a second of silence.
void FeedLikeTheApp(Probe& probe, std::span<const float> stereo, const ProbeOptions& options)
{
    const std::vector<float> silence(kTickFrames * 2, 0.f);
    std::uint32_t seed = 777u;
    size_t read = 0;
    int ticks = 0;
    int silentTicks = 0;

    for (double tick = 1.0 / options.fps; read < stereo.size(); tick += 1.0 / options.fps, ++ticks)
    {
        seed = seed * 1664525u + 1013904223u;
        const double jitter = (static_cast<double>(seed >> 8) / (1u << 24) - 0.5) / 10.0;
        const double now = tick + jitter / options.fps;
        const auto chunks = static_cast<size_t>(std::max(0.0, now * kRate / options.deviceFrames));
        const size_t arrived = std::min(stereo.size(), chunks * options.deviceFrames * 2);

        if (arrived <= read)
        {
            probe.ListenToTick(options.fillSilence ? silence : std::span<const float>());
            ++silentTicks;
            continue;
        }

        probe.ListenToTick(stereo.subspan(read, arrived - read));
        read = arrived;
    }

    std::printf("fed like the app: %d ticks, %d of them empty\n", ticks, silentTicks);
}

} // namespace

int main(int argc, char* argv[])
{
    ProbeOptions options;

    if (!ReadOptions(argc, argv, options))
    {
        std::fprintf(stderr, "usage: beat_probe FILE [--gain DB] [--onsets]\n"
                             "       beat_probe --demo four-on-the-floor|breakbeat|half-time|quiet|"
                             "trance|eurodance|trance-breakdown [SECONDS] [--bpm BPM] [--gain DB]"
                             " [--onsets]\n"
                             "  either with --device-buffer FRAMES [--fps FPS] [--fill-silence]\n");
        return 1;
    }

    gv::test::SyntheticSong song = LoadAudio(options);
    std::vector<float>& stereo = song.stereo;
    const auto gain = static_cast<float>(std::pow(10.0, options.gainDb / 20.0));

    for (float& sample : stereo)
        sample *= gain;

    if (stereo.empty())
        return 1;

    PrintLevel(stereo);
    Probe probe(options.printOnsets, song.beats);

    if (options.deviceFrames > 0)
        FeedLikeTheApp(probe, stereo, options);
    else
        FeedEvenTicks(probe, stereo);

    probe.PrintTotals();
    return 0;
}
