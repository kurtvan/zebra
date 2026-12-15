// An LFO following a Beat node's tempo (engine/LfoBeatCounter, model/nodes/LfoNode.cpp): its cycle
// in beats of that tempo, started on the beat with the Beat's Phase wired in too. Ticks at 60 a
// second, the Beat's numbers made up.

#include "engine/LfoBeatCounter.hpp"
#include "model/nodes/LfoNode.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <vector>

using namespace gv;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double kTick = 1.0 / 60.0;

/// A Beat and a saw LFO every `beats` beats, the Beat's Tempo wired in, and its Phase if
/// `withPhase`. Ticks like the engine: the LFO's output from the count so far, then the count
/// moved on.
struct BeatLfoTicks {
    BeatLfoTicks(float beats, bool withPhase)
    {
        beat = model::AddNode(graph, model::NodeType::Beat, 0, 0);
        lfo = model::AddNode(graph, model::NodeType::Lfo, 0, 0);
        auto& params = model::ParamsOf<model::LfoParams>(*graph.Find(lfo));
        params.shape = model::LfoShape::Saw;
        params.beats = beats;
        WireIn(2, model::kBeatTempoOutput);
        if (withPhase)
            WireIn(3, model::kBeatPhaseOutput);
    }

    void WireIn(int param, int output)
    {
        const int input = model::ParamInput(*graph.Find(lfo), param);
        REQUIRE(model::Connect(graph, beat, lfo, input, {}, output));
    }

    /// One tick with the Beat at `bpm` and `phase`: the LFO's output.
    auto Tick(double bpm, double phase) -> float
    {
        model::SignalInputs inputs;
        inputs.levels[model::SignalKey(beat, model::kBeatTempoOutput)] =
            model::BeatTempoFromBpm(bpm);
        inputs.levels[model::SignalKey(beat, model::kBeatPhaseOutput)] = static_cast<float>(phase);
        counter.AddLevelsTo(inputs.levels);

        const auto values = model::EvaluateSignals(graph, inputs);
        counter.Advance(graph, values, kTick);
        return values.at(lfo);
    }

    model::Graph graph;
    std::string beat;
    std::string lfo;
    engine::LfoBeatCounter counter;
};

/// The times (in seconds, a tick each) a saw's output went back down: where its cycles start.
auto CycleStarts(const std::vector<float>& outputs) -> std::vector<double>
{
    std::vector<double> starts;
    for (size_t i = 1; i < outputs.size(); ++i)
    {
        if (outputs[i] < outputs[i - 1])
            starts.push_back(static_cast<double>(i) * kTick);
    }
    return starts;
}

} // namespace

TEST_CASE("lfo beats: the Tempo output's scale, 60..200 BPM over 0..1, both ways")
{
    CHECK(model::BeatTempoFromBpm(0.0) == 0.f); // before any tempo
    CHECK(model::BeatTempoFromBpm(130.0) == 0.5f);
    CHECK(model::BeatTempoFromBpm(300.0) == 1.f);
    CHECK(model::BpmFromBeatTempo(0.f) == 60.0);
    CHECK_THAT(model::BpmFromBeatTempo(model::BeatTempoFromBpm(120.0)), WithinAbs(120.0, 1e-4));
}

TEST_CASE("lfo beats: a Beat at 120 BPM and a 4-beat cycle give a 2 s cycle")
{
    BeatLfoTicks ticks(4.f, false);
    std::vector<float> outputs;
    for (int i = 0; i < 60 * 10; ++i)
        outputs.push_back(ticks.Tick(120.0, 0.0));

    const auto starts = CycleStarts(outputs);
    REQUIRE(starts.size() == 4);
    for (size_t i = 1; i < starts.size(); ++i)
        CHECK_THAT(starts[i] - starts[i - 1], WithinAbs(2.0, kTick));
}

TEST_CASE("lfo beats: a change of tempo changes the speed, with no jump")
{
    BeatLfoTicks ticks(4.f, false);
    float last = ticks.Tick(120.0, 0.0);
    for (int i = 1; i < 60 * 10; ++i)
    {
        const double bpm = i < 60 * 5 ? 120.0 : 140.0;
        const float now = ticks.Tick(bpm, 0.0);
        const bool wrapped = now < last;
        if (!wrapped)
            CHECK(now - last <= static_cast<float>(kTick * 140.0 / 60.0 / 4.0) + 1e-4f);
        last = now;
    }
}

TEST_CASE("lfo beats: with the Beat's Phase wired in, each cycle starts within 30 ms of a beat")
{
    const double bpm = 128.0; // beats that don't fall on ticks
    const double beatSeconds = 60.0 / bpm;
    BeatLfoTicks ticks(2.f, true);
    std::vector<float> outputs;
    for (int i = 0; i < 60 * 10; ++i)
    {
        const double beats = static_cast<double>(i) * kTick / beatSeconds + 0.3;
        outputs.push_back(ticks.Tick(bpm, beats - std::floor(beats)));
    }

    const auto starts = CycleStarts(outputs);
    REQUIRE(starts.size() >= 9);
    for (size_t i = 0; i < starts.size(); ++i)
    {
        // Beats fall at (k - 0.3) beats.
        const double beatsIn = starts[i] / beatSeconds + 0.3;
        const double sinceBeat = (beatsIn - std::floor(beatsIn)) * beatSeconds;
        CHECK(sinceBeat < 0.030);
        if (i > 0) // every 2 beats, not every beat
            CHECK_THAT(starts[i] - starts[i - 1], WithinAbs(2.0 * beatSeconds, kTick));
    }
}

TEST_CASE("lfo beats: an LFO unwired from the Tempo is no longer counted")
{
    BeatLfoTicks ticks(1.f, false);
    ticks.Tick(120.0, 0.0);
    std::map<std::string, float> levels;
    ticks.counter.AddLevelsTo(levels);
    CHECK(levels.size() == 1);

    REQUIRE(model::Disconnect(ticks.graph, ticks.lfo,
                              model::ParamInput(*ticks.graph.Find(ticks.lfo), 2)));
    ticks.Tick(120.0, 0.0);
    levels.clear();
    ticks.counter.AddLevelsTo(levels);
    CHECK(levels.empty());
}
