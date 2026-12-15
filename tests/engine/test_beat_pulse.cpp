// The Beat node's numbers (engine/BeatPulse.cpp): the pulse's shapes, its decay in beats, its
// height, the phase and tempo outputs, and the lead.

#include "engine/BeatPulse.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace gv;
using Catch::Matchers::WithinAbs;
using model::BeatOutput;
using model::BeatParams;
using model::PulseShape;

namespace {

/// A locked beat at `bpm`, `since` seconds after it.
auto BeatAt(double bpm, double since) -> engine::BeatState
{
    engine::BeatState state;
    state.locked = true;
    state.bpm = bpm;
    state.beatSeconds = 60.0 / bpm;
    state.secondsSinceBeat = since;
    state.phase = since / state.beatSeconds;
    return state;
}

auto PulseOf(PulseShape shape, double decayBeats, const engine::BeatState& state) -> float
{
    BeatParams params;
    params.shape = shape;
    params.decayBeats = decayBeats;
    return engine::BeatOutputValue(params, state);
}

} // namespace

TEST_CASE("beat pulse: each shape starts at 1 on the beat and is 0 once its decay is over",
          "[beat]")
{
    for (PulseShape shape : {PulseShape::Exponential, PulseShape::Linear, PulseShape::Gate})
    {
        CAPTURE(static_cast<int>(shape));
        CHECK(engine::PulseShapeAt(shape, 0.0) == 1.f);
        CHECK(engine::PulseShapeAt(shape, 1.0) == 0.f);
        CHECK(engine::PulseShapeAt(shape, 1.5) == 0.f);
        CHECK(engine::PulseShapeAt(shape, -0.1) == 0.f);
    }

    CHECK_THAT(engine::PulseShapeAt(PulseShape::Linear, 0.25), WithinAbs(0.75, 1e-6));
    CHECK(engine::PulseShapeAt(PulseShape::Gate, 0.99) == 1.f);
    // Exponential falls fast: below a quarter of the way down at a third of its decay.
    CHECK(engine::PulseShapeAt(PulseShape::Exponential, 1.0 / 3.0) < 0.2f);
    CHECK(engine::PulseShapeAt(PulseShape::Exponential, 0.99) < 0.01f);
}

TEST_CASE("beat pulse: the decay is in beats, so it lasts as long at 90 and 174 BPM", "[beat]")
{
    for (double bpm : {90.0, 174.0})
    {
        CAPTURE(bpm);
        const double beat = 60.0 / bpm;

        // A quarter beat (the default): half-way through the fall at an eighth of a beat.
        CHECK_THAT(PulseOf(PulseShape::Linear, 0.25, BeatAt(bpm, beat / 8.0)),
                   WithinAbs(0.5, 1e-5));
        CHECK(PulseOf(PulseShape::Gate, 0.25, BeatAt(bpm, beat * 0.24)) == 1.f);
        CHECK(PulseOf(PulseShape::Gate, 0.25, BeatAt(bpm, beat * 0.26)) == 0.f);
        // A whole beat still reaches 0 before the next.
        CHECK(PulseOf(PulseShape::Linear, 1.0, BeatAt(bpm, beat * 0.999)) < 0.002f);
    }
}

TEST_CASE("beat pulse: it jumps to 1, or as high as the beat is strong when following strength",
          "[beat]")
{
    engine::BeatState state = BeatAt(120.0, 0.0);
    state.strength = 0.4f;
    BeatParams params;
    params.shape = PulseShape::Gate;

    CHECK(engine::BeatOutputValue(params, state) == 1.f);

    params.followStrength = true;
    CHECK(engine::BeatOutputValue(params, state) == 0.4f);
}

TEST_CASE("beat pulse: no beat heard yet gives 0", "[beat]")
{
    CHECK(engine::BeatOutputValue(BeatParams{}, engine::BeatState{}) == 0.f);
}

TEST_CASE("beat pulse: phase is the beat's phase; tempo spreads 60..200 BPM over 0..1", "[beat]")
{
    BeatParams params;
    params.output = BeatOutput::Phase;
    CHECK_THAT(engine::BeatOutputValue(params, BeatAt(120.0, 0.125)), WithinAbs(0.25, 1e-6));

    params.output = BeatOutput::Tempo;
    CHECK_THAT(engine::BeatOutputValue(params, BeatAt(130.0, 0.0)), WithinAbs(0.5, 1e-6));
    CHECK(engine::BeatOutputValue(params, BeatAt(220.0, 0.0)) == 1.f);
    CHECK(engine::BeatOutputValue(params, engine::BeatState{}) == 0.f);
}

TEST_CASE("beat pulse: the lead is the measured latency, 40 ms without one, or the node's own",
          "[beat]")
{
    BeatParams params;
    CHECK_THAT(engine::LeadSeconds(params, 63.0), WithinAbs(0.063, 1e-9));
    CHECK_THAT(engine::LeadSeconds(params, std::nullopt), WithinAbs(0.040, 1e-9));

    params.measuredLead = false;
    params.leadMs = 15.0;
    CHECK_THAT(engine::LeadSeconds(params, 63.0), WithinAbs(0.015, 1e-9));
}
