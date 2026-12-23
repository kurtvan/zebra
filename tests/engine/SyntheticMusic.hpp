#pragma once

// Synthetic music for the beat tests and tools/beat_probe: a kick, a syncopated bass line, hats,
// snares, supersaw pads and noise, swung, as stereo audio, and whole songs with a breakdown. Rougher
// than a click track, as real music is.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

namespace gv::test {

constexpr int kMusicRate = 48000;

/// A bass note: when it starts and how long it lasts (in beats), and its pitch.
struct BassNote {
    double beat{0.0};
    double beats{0.5};
    double hz{55.0};
};

/// One bar of a groove, repeated. Times are in beats from the bar's start, before swing.
struct Groove {
    double bpm{120.0};
    std::vector<double> kicks;
    std::vector<double> snares;
    std::vector<double> hats;
    std::vector<BassNote> bass;
    std::vector<double> pads; //!< A supersaw chord's notes (Hz), held all bar.
    double padLevel{0.25};    //!< The pad chord's level against the kick's.
    double swing{0.0};        //!< Of a 16th: how late every second 16th note falls.
    double peak{0.8};   //!< The loudest sample, after mixing.
    double noise{0.01}; //!< The background hiss's level.
};

/// A piece of synthetic music and the moments a beat tracker should find.
struct SyntheticSong {
    std::vector<float> stereo;
    std::vector<double> beats; //!< Every beat's time, kicked or not (seconds).
    std::vector<double> kicks; //!< Every kick's time (seconds).
};

namespace music {

/// A fixed-seed noise source, the same on every run.
class Noise
{
public:
    auto Next() -> double
    {
        m_state = m_state * 1664525u + 1013904223u;
        return static_cast<double>(m_state >> 8) / static_cast<double>(1u << 23) - 1.0;
    }

private:
    std::uint32_t m_state{2024u};
};

/// Adds `sample` to both channels at frame `frame`, if it's inside the song.
inline void AddToFrame(std::vector<float>& stereo, size_t frame, double sample)
{
    if (frame * 2 + 1 >= stereo.size())
        return;

    stereo[frame * 2] += static_cast<float>(sample);
    stereo[frame * 2 + 1] += static_cast<float>(sample);
}

/// A kick drum: a sine falling from 150 to 50 Hz, a 0.15 s decay, and a click on its attack.
inline void AddKick(std::vector<float>& stereo, double at)
{
    const auto start = static_cast<size_t>(std::llround(at * kMusicRate));
    double phase = 0.0;

    for (size_t i = 0; i < static_cast<size_t>(0.3 * kMusicRate); ++i)
    {
        const double t = static_cast<double>(i) / kMusicRate;
        const double hz = 50.0 + 100.0 * std::exp(-t / 0.03);
        phase += 2.0 * std::numbers::pi * hz / kMusicRate;

        const double body = std::sin(phase) * std::exp(-t / 0.15);
        const double click = std::sin(2.0 * std::numbers::pi * 2500.0 * t) * std::exp(-t / 0.003);
        AddToFrame(stereo, start + i, 0.9 * body + 0.2 * click);
    }
}

/// A bass note: a soft sawtooth with a 5 ms attack, held, then let go.
inline void AddBassNote(std::vector<float>& stereo, double at, double seconds, double hz)
{
    const auto start = static_cast<size_t>(std::llround(at * kMusicRate));
    const auto length = static_cast<size_t>(seconds * kMusicRate);

    for (size_t i = 0; i < length; ++i)
    {
        const double t = static_cast<double>(i) / kMusicRate;
        const double cycle = t * hz - std::floor(t * hz);
        const double saw = std::sin(2.0 * std::numbers::pi * cycle) +
                           0.4 * std::sin(4.0 * std::numbers::pi * cycle);
        const double attack = std::min(1.0, t / 0.005);
        const double release = std::min(1.0, (seconds - t) / 0.02);
        AddToFrame(stereo, start + i, 0.5 * saw * attack * release * std::exp(-t / 0.4));
    }
}

/// A noise burst (`bright`: mostly highs, a hat; else full, a snare with a 180 Hz body).
inline void AddNoiseHit(std::vector<float>& stereo, double at, bool bright, Noise& noise)
{
    const auto start = static_cast<size_t>(std::llround(at * kMusicRate));
    const double decay = bright ? 0.03 : 0.12;
    double last = 0.0;

    for (size_t i = 0; i < static_cast<size_t>(5.0 * decay * kMusicRate); ++i)
    {
        const double t = static_cast<double>(i) / kMusicRate;
        const double white = noise.Next();
        const double highs = white - last; // a first difference: little left below 1 kHz
        last = white;

        const double body = std::sin(2.0 * std::numbers::pi * 180.0 * t);
        const double sample = bright ? 0.15 * highs : 0.35 * white + 0.4 * body;
        AddToFrame(stereo, start + i, sample * std::exp(-t / decay));
    }
}

/// A supersaw: seven sawtooths detuned around `hz`, softened by a one-pole low-pass, with a 50 ms
/// attack and release, as a trance pad.
inline void
AddSupersaw(std::vector<float>& stereo, double at, double seconds, double hz, double level)
{
    constexpr int kVoices = 7;
    constexpr double kDetune = 0.004; //!< The outermost voices' pitch, as a share of `hz`.
    constexpr double kFade = 0.05;
    const auto start = static_cast<size_t>(std::llround(at * kMusicRate));
    const auto length = static_cast<size_t>(seconds * kMusicRate);
    double cycles[kVoices]{};
    double softened = 0.0;

    for (int voice = 0; voice < kVoices; ++voice)
        cycles[voice] = 0.37 * voice; // each voice starts at its own point in its cycle

    for (size_t i = 0; i < length; ++i)
    {
        const double t = static_cast<double>(i) / kMusicRate;
        double saws = 0.0;

        for (int voice = 0; voice < kVoices; ++voice)
        {
            const double detune = kDetune * (voice - kVoices / 2) / (kVoices / 2);
            cycles[voice] += hz * (1.0 + detune) / kMusicRate;
            saws += 2.0 * (cycles[voice] - std::floor(cycles[voice])) - 1.0;
        }

        softened += 0.2 * (saws / kVoices - softened);
        const double fade = std::min({1.0, t / kFade, (seconds - t) / kFade});
        AddToFrame(stereo, start + i, level * softened * fade);
    }
}

/// Moves every second 16th note (x.25, x.75) later by `swing` of a 16th.
inline auto SwingBeat(double beat, double swing) -> double
{
    const double sixteenths = beat * 4.0;
    const bool offSixteenth = std::fmod(std::round(sixteenths), 2.0) == 1.0;
    const bool onGrid = std::abs(sixteenths - std::round(sixteenths)) < 1e-6;

    if (!offSixteenth || !onGrid)
        return beat;

    return beat + swing * 0.25;
}

/// Scales the song so its loudest sample is `peak`, then adds hiss at `noise`.
inline void SetLevel(std::vector<float>& stereo, double peak, double noise, Noise& source)
{
    float loudest = 1e-9f;

    for (float sample : stereo)
        loudest = std::max(loudest, std::abs(sample));

    const double scale = peak / loudest;

    for (float& sample : stereo)
        sample = static_cast<float>(sample * scale + noise * peak * source.Next());
}

/// Plays `groove`'s bar at bar start `barStart` (seconds) into `song`.
inline void PlayBar(SyntheticSong& song, const Groove& groove, double barStart, Noise& noise)
{
    const double beat = 60.0 / groove.bpm;
    const auto timeOf = [&](double at) { return barStart + SwingBeat(at, groove.swing) * beat; };

    for (double kick : groove.kicks)
    {
        AddKick(song.stereo, timeOf(kick));
        song.kicks.push_back(timeOf(kick));
    }

    for (const BassNote& note : groove.bass)
        AddBassNote(song.stereo, timeOf(note.beat), note.beats * beat, note.hz);

    for (double snare : groove.snares)
        AddNoiseHit(song.stereo, timeOf(snare), false, noise);

    for (double hat : groove.hats)
        AddNoiseHit(song.stereo, timeOf(hat), true, noise);

    for (double hz : groove.pads)
        AddSupersaw(song.stereo, barStart, 4.0 * beat, hz, groove.padLevel);

    for (int i = 0; i < 4; ++i)
        song.beats.push_back(barStart + i * beat);
}

} // namespace music

/// `seconds` of `groove`, repeated bar after bar from 0.1 s.
inline auto PlayGroove(const Groove& groove, double seconds) -> SyntheticSong
{
    SyntheticSong song;
    song.stereo.assign(static_cast<size_t>(seconds * kMusicRate) * 2, 0.f);
    music::Noise noise;
    const double bar = 4.0 * 60.0 / groove.bpm;

    for (double start = 0.1; start < seconds; start += bar)
        music::PlayBar(song, groove, start, noise);

    music::SetLevel(song.stereo, groove.peak, groove.noise, noise);
    return song;
}

/// A part of a song: a groove played for some bars.
struct Section {
    Groove groove;
    int bars{8};
};

/// `sections` one after another from 0.1 s, at the first section's tempo and level.
inline auto PlaySections(const std::vector<Section>& sections) -> SyntheticSong
{
    const Groove& first = sections.front().groove;
    const double bar = 4.0 * 60.0 / first.bpm;
    int bars = 0;

    for (const Section& section : sections)
        bars += section.bars;

    SyntheticSong song;
    song.stereo.assign(static_cast<size_t>((0.6 + bars * bar) * kMusicRate) * 2, 0.f);
    music::Noise noise;
    double start = 0.1;

    for (const Section& section : sections)
    {
        for (int i = 0; i < section.bars; ++i, start += bar)
            music::PlayBar(song, section.groove, start, noise);
    }

    music::SetLevel(song.stereo, first.peak, first.noise, noise);
    return song;
}

/// House at 124 BPM: a kick on every beat, the bass between the kicks, open hats on the off-beats,
/// a clap on 2 and 4, a little swing.
inline auto FourOnTheFloor() -> Groove
{
    Groove groove;
    groove.bpm = 124.0;
    groove.kicks = {0.0, 1.0, 2.0, 3.0};
    groove.snares = {1.0, 3.0};
    groove.hats = {0.5, 1.5, 2.5, 3.5, 0.25, 1.75, 2.75};
    groove.bass = {{0.5, 0.25, 55.0},  {0.75, 0.25, 55.0}, {1.5, 0.5, 65.4}, {2.5, 0.25, 49.0},
                   {2.75, 0.25, 49.0}, {3.25, 0.25, 73.4}, {3.5, 0.5, 55.0}};
    groove.swing = 0.2;
    groove.noise = 0.02;
    return groove;
}

/// A breakbeat at 170 BPM: kicks on 1 and the and of 2, snares on 2 and 4 with ghost notes,
/// eighth hats, a bass line that follows the kicks.
inline auto Breakbeat() -> Groove
{
    Groove groove;
    groove.bpm = 170.0;
    groove.kicks = {0.0, 2.5};
    groove.snares = {1.0, 3.0, 1.75, 3.25};
    groove.hats = {0.0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.5};
    groove.bass = {{0.0, 1.5, 41.2}, {2.5, 1.0, 49.0}, {3.5, 0.5, 55.0}};
    groove.noise = 0.02;
    return groove;
}

/// Half-time hip-hop at 90 BPM: kicks on 1, the and of 2 and the a of 3, one snare on 3, swung
/// sixteenth hats, a long bass note under each kick.
inline auto HalfTimeHipHop() -> Groove
{
    Groove groove;
    groove.bpm = 90.0;
    groove.kicks = {0.0, 1.5, 2.75};
    groove.snares = {2.0};
    for (int i = 0; i < 16; ++i)
        groove.hats.push_back(i * 0.25);
    groove.bass = {{0.0, 1.25, 43.7}, {1.5, 1.0, 49.0}, {2.75, 1.0, 36.7}};
    groove.swing = 0.5;
    groove.noise = 0.02;
    return groove;
}

/// FourOnTheFloor at -30 dBFS, as a quiet capture from another app might be.
inline auto QuietFourOnTheFloor() -> Groove
{
    Groove groove = FourOnTheFloor();
    groove.peak = std::pow(10.0, -30.0 / 20.0);
    return groove;
}

/// 90s trance at 138 BPM: a kick on every beat, claps on 2 and 4, 16th hats, a rolling bass on the
/// three 16ths after each kick, and a supersaw A minor chord.
inline auto Trance() -> Groove
{
    Groove groove;
    groove.bpm = 138.0;
    groove.kicks = {0.0, 1.0, 2.0, 3.0};
    groove.snares = {1.0, 3.0};

    for (int i = 0; i < 16; ++i)
    {
        groove.hats.push_back(i * 0.25);

        if (i % 4 != 0)
            groove.bass.push_back({i * 0.25, 0.25, 55.0});
    }

    groove.pads = {220.0, 261.6, 329.6};
    groove.noise = 0.02;
    return groove;
}

/// Eurodance at 132 BPM: a kick on every beat, claps on 2 and 4, the bass and open hats on the
/// off-beats, and a supersaw C major chord.
inline auto Eurodance() -> Groove
{
    Groove groove;
    groove.bpm = 132.0;
    groove.kicks = {0.0, 1.0, 2.0, 3.0};
    groove.snares = {1.0, 3.0};
    groove.hats = {0.5, 1.5, 2.5, 3.5};
    groove.bass = {{0.5, 0.5, 65.4}, {1.5, 0.5, 65.4}, {2.5, 0.5, 49.0}, {3.5, 0.5, 55.0}};
    groove.pads = {261.6, 329.6, 392.0};
    groove.padLevel = 0.15;
    groove.noise = 0.02;
    return groove;
}

/// Trance with a breakdown: 16 bars, 18 bars (31 s) of the pads alone, then 16 bars again.
inline auto TranceWithBreakdown(double bpm = 138.0) -> SyntheticSong
{
    Groove full = Trance();
    full.bpm = bpm;
    Groove breakdown;
    breakdown.bpm = bpm;
    breakdown.pads = full.pads;
    breakdown.padLevel = full.padLevel;

    return PlaySections({{full, 16}, {breakdown, 18}, {full, 16}});
}

/// The groove named `name` (four-on-the-floor, breakbeat, half-time, quiet, trance, eurodance);
/// false if none is.
inline auto GrooveNamed(const std::string& name, Groove& groove) -> bool
{
    if (name == "four-on-the-floor")
        groove = FourOnTheFloor();
    else if (name == "breakbeat")
        groove = Breakbeat();
    else if (name == "half-time")
        groove = HalfTimeHipHop();
    else if (name == "quiet")
        groove = QuietFourOnTheFloor();
    else if (name == "trance")
        groove = Trance();
    else if (name == "eurodance")
        groove = Eurodance();
    else
        return false;

    return true;
}

} // namespace gv::test
