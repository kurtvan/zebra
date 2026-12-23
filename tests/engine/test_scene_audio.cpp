// A scene's audio nodes together: Audio In -> Band -> Envelope or Beat, as the engine feeds them
// each tick.

#include "engine/ClickTrack.hpp"
#include "engine/SceneAudio.hpp"
#include "model/nodes/BandNode.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

using namespace gv;
using model::NodeType;

namespace {

constexpr int kRate = 48000;
constexpr size_t kChunk = kRate / 60 * 2;

/// One second of a stereo sine at `hz`, half as loud as it can be.
auto Sine(double hz) -> std::vector<float>
{
    std::vector<float> stereo;
    for (size_t i = 0; i < static_cast<size_t>(kRate); ++i)
    {
        const auto sample = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / kRate));
        stereo.push_back(sample);
        stereo.push_back(sample);
    }
    return stereo;
}

struct Scene
{
    model::Graph graph;
    std::string audio = model::AddNode(graph, NodeType::AudioIn, 0, 0);

    /// A Band set to `preset`, wired from `from`.
    auto Band(const model::BandPreset& preset, const std::string& from) -> std::string
    {
        const std::string id = model::AddNode(graph, NodeType::Band, 0, 0);
        model::ParamsOf<model::BandParams>(*graph.Find(id)) = {preset.low, preset.high};
        REQUIRE(model::Connect(graph, from, id, 0));
        return id;
    }
    /// An Envelope, wired from `from` (empty: nothing).
    auto Envelope(const std::string& from) -> std::string
    {
        const std::string id = model::AddNode(graph, NodeType::Envelope, 0, 0);
        if (!from.empty())
            REQUIRE(model::Connect(graph, from, id, 0));
        return id;
    }
    /// A Beat, wired from `from` (empty: nothing).
    auto Beat(const std::string& from) -> std::string
    {
        const std::string id = model::AddNode(graph, NodeType::Beat, 0, 0);
        if (!from.empty())
            REQUIRE(model::Connect(graph, from, id, 0));
        return id;
    }
    /// Feeds `stereo` a tick at a time, with Number outputs at `signals`; returns the levels after it.
    auto Feed(const std::vector<float>& stereo, const model::SignalValues& signals = {}) -> std::map<std::string, float>
    {
        for (size_t at = 0; at < stereo.size(); at += kChunk)
            sceneAudio.Process(graph, std::span<const float>(stereo).subspan(at, std::min(kChunk, stereo.size() - at)), kRate, signals);
        return sceneAudio.Levels();
    }
    engine::SceneAudio sceneAudio;
};

} // namespace

TEST_CASE("scene audio: an Envelope behind a bass Band rises for 60 Hz and not for 8 kHz", "[scene-audio]")
{
    for (const double hz : {60.0, 8000.0})
    {
        INFO(hz << " Hz");
        Scene scene;
        const auto bass = scene.Band(model::kBandPresets[0], scene.audio);
        const auto followBass = scene.Envelope(bass);
        const auto followBassToo = scene.Envelope(bass); // two Envelopes off one Band
        const auto treble = scene.Band(model::kBandPresets[2], scene.audio);
        const auto followTreble = scene.Envelope(treble);
        const auto followAll = scene.Envelope(scene.audio);

        const auto levels = scene.Feed(Sine(hz));
        CHECK(levels.at(followAll) > 0.5f);
        CHECK(levels.at(followBassToo) == levels.at(followBass));
        if (hz < 100.0)
        {
            CHECK(levels.at(followBass) > 0.5f);
            CHECK(levels.at(followTreble) < 0.05f);
        }
        else
        {
            CHECK(levels.at(followBass) < 0.05f);
            CHECK(levels.at(followTreble) > 0.5f);
        }
    }
}

TEST_CASE("scene audio: a Band after a Band narrows it; an Envelope with no audio reaching it stays at 0", "[scene-audio]")
{
    Scene scene;
    const auto mid = scene.Band(model::kBandPresets[1], scene.audio);
    const auto narrow = scene.Band({"", 250.0, 600.0}, mid);
    const auto followMid = scene.Envelope(mid);
    const auto followNarrow = scene.Envelope(narrow);
    // Levels as they are, without auto-level raising the little that's left to 1.
    for (const auto& id : {followMid, followNarrow})
        model::ParamsOf<model::EnvelopeParams>(*scene.graph.Find(id)).autoLevel = false;
    const auto loose = model::AddNode(scene.graph, NodeType::Band, 0, 0); // nothing wired into it
    const auto followLoose = scene.Envelope(loose);
    const auto alone = scene.Envelope("");

    const auto levels = scene.Feed(Sine(1500.0));
    CHECK(levels.at(followMid) > 0.4f); // the tone is 0.5 loud
    CHECK(levels.at(followNarrow) < 0.05f);
    CHECK(levels.at(followLoose) == 0.f);
    CHECK(levels.at(alone) == 0.f);

    // A removed Envelope is forgotten.
    model::RemoveNode(scene.graph, followMid);
    CHECK(scene.Feed(Sine(1500.0)).count(followMid) == 0);
}

TEST_CASE("scene audio: Number wires move a Band's range and an Envelope's settings", "[scene-audio]")
{
    Scene scene;
    // From 400 Hz up: under half way along the slider's track (20 Hz to 20 kHz by ratio).
    const auto upper = scene.Band({"", 400.0, model::kBandMaxHz}, scene.audio);
    const auto follow = scene.Envelope(upper);
    model::ParamsOf<model::EnvelopeParams>(*scene.graph.Find(follow)).autoLevel = false;
    const auto lfo = model::AddNode(scene.graph, NodeType::Lfo, 0, 0);
    REQUIRE(model::Connect(scene.graph, lfo, upper, model::ParamInput(*scene.graph.Find(upper), 0)));
    scene.graph.Find(upper)->depths["low"] = -1.f; // a full signal takes the low end half the track down: the bottom

    CHECK(scene.Feed(Sine(60.0), {{lfo, 0.5f}}).at(follow) < 0.05f); // the middle: 400 Hz up, as set
    CHECK(scene.Feed(Sine(60.0), {{lfo, 1.f}}).at(follow) > 0.4f);   // down to 20 Hz: the 60 Hz tone passes

    // The Envelope's threshold moved to its top shuts the level.
    REQUIRE(model::Connect(scene.graph, lfo, follow, model::ParamInput(*scene.graph.Find(follow), 3)));
    CHECK(scene.Feed(Sine(60.0), {{lfo, 1.f}}).at(follow) == 0.f);
}

TEST_CASE("scene audio: a preset hears only what's wired into its Audio input", "[scene-audio]")
{
    Scene scene;
    const auto wired = model::AddNode(scene.graph, NodeType::MilkdropPreset, 0, 0);
    REQUIRE(model::Connect(scene.graph, scene.audio, wired, model::kPresetAudioInput));
    const auto deaf = model::AddNode(scene.graph, NodeType::MilkdropPreset, 0, 0);
    const auto bass = model::AddNode(scene.graph, NodeType::MilkdropPreset, 0, 0);
    REQUIRE(model::Connect(scene.graph, scene.Band(model::kBandPresets[0], scene.audio), bass, model::kPresetAudioInput));
    REQUIRE(model::ValidateGraph(scene.graph) == std::vector<model::GraphError>{{"", "There's no viewport."}});

    // RMS of what each preset hears over a tick of `hz`, after a second of it (so the filters settle).
    auto heard = [&](double hz) {
        const auto tone = Sine(hz);
        scene.Feed(std::vector<float>(tone.begin(), tone.end() - static_cast<long>(kChunk)));
        const std::span<const float> last = std::span<const float>(tone).last(kChunk);
        scene.sceneAudio.Process(scene.graph, last, kRate);
        const auto& audio = scene.sceneAudio.PresetAudio();
        REQUIRE(audio.size() == 3);
        CHECK_FALSE(audio.at(deaf).has_value()); // nothing wired: silence
        REQUIRE(audio.at(wired).has_value());
        CHECK(audio.at(wired)->data() == last.data()); // the input itself
        REQUIRE(audio.at(bass).has_value());
        REQUIRE(audio.at(bass)->size() == last.size());
        double sum = 0.0;
        for (const float sample : *audio.at(bass))
            sum += static_cast<double>(sample) * sample;
        return std::sqrt(sum / static_cast<double>(last.size()));
    };
    CHECK(heard(60.0) > 0.3);   // the tone's RMS is about 0.35
    CHECK(heard(8000.0) < 0.01); // cut by the bass Band

    // A removed preset is forgotten.
    model::RemoveNode(scene.graph, deaf);
    scene.Feed(Sine(60.0));
    CHECK(scene.sceneAudio.PresetAudio().count(deaf) == 0);
}

TEST_CASE("scene audio: Audio In and a followed Band report their level for the canvas's meters",
          "[scene-audio]")
{
    Scene scene;
    const auto bass = scene.Band(model::kBandPresets[0], scene.audio);
    scene.Envelope(bass);

    const auto levels = scene.Feed(Sine(60.0));
    CHECK(levels.at(scene.audio) ==
          Catch::Approx(0.354f).margin(0.02f)); // a sine of 0.5 has an RMS of 0.354
    CHECK(levels.at(bass) > 0.2f);
}

TEST_CASE("scene audio: a Beat puts out pulse, phase and tempo from one tracker, and its BPM and "
          "lock for the readout; unwired, 0",
          "[scene-audio][beat]")
{
    Scene scene;
    const auto beat = scene.Beat(scene.audio);
    const auto deaf = scene.Beat("");

    const auto levels = scene.Feed(test::ClickTrack(test::SteadyClicks(130.0, 0.1, 10.0), 10.0));

    // 130 BPM, half-way from 60 to 200.
    const float tempo = levels.at(model::SignalKey(beat, model::kBeatTempoOutput));
    CHECK(tempo == Catch::Approx(0.5f).margin(0.01f));
    const float phase = levels.at(model::SignalKey(beat, model::kBeatPhaseOutput));
    CHECK(phase >= 0.f);
    CHECK(phase < 1.f);
    CHECK(levels.contains(model::SignalKey(beat, model::kBeatPulseOutput)));

    // For the canvas's readout: the tempo in BPM, and that it's locked.
    CHECK(levels.at(model::SignalKey(beat, model::kBeatBpmLevel)) ==
          Catch::Approx(130.f).margin(1));
    CHECK(levels.at(model::SignalKey(beat, model::kBeatLockedLevel)) == 1.f);

    for (int output = 0; output < 3; ++output)
        CHECK(levels.at(model::SignalKey(deaf, output)) == 0.f);
}

TEST_CASE("scene audio: a locked Beat leads by the measured audio latency, or by its own lead",
          "[scene-audio][beat]")
{
    const auto clicks = test::ClickTrack(test::SteadyClicks(120.0, 0.1, 10.0), 10.0);
    auto phaseWith = [&](std::optional<double> latencyMs, std::optional<double> ownLeadMs) {
        Scene scene;
        const auto beat = scene.Beat(scene.audio);
        auto& params = model::ParamsOf<model::BeatParams>(*scene.graph.Find(beat));
        params.measuredLead = !ownLeadMs;
        params.leadMs = ownLeadMs.value_or(0.0);
        scene.sceneAudio.SetAudioLatency(latencyMs);
        return scene.Feed(clicks).at(model::SignalKey(beat, model::kBeatPhaseOutput));
    };

    // 100 ms measured against the 40 ms used without a measurement: 60 ms, an eighth of a 120 BPM
    // beat.
    const double ahead = phaseWith(100.0, std::nullopt) - phaseWith(std::nullopt, std::nullopt);
    CHECK(ahead - std::round(ahead) == Catch::Approx(0.12).margin(0.01));

    // Its own lead wins over the measured one.
    CHECK(phaseWith(10.0, 100.0) == Catch::Approx(phaseWith(100.0, std::nullopt)).margin(1e-4));
}
