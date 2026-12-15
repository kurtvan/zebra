// The Beat node's numbers: the pulse's shape and height, the phase, and the tempo spread over 0..1.

#include "engine/BeatPulse.hpp"

#include <algorithm>
#include <cmath>

namespace gv::engine {

namespace {

constexpr double kTempoLow = 60.0;   //!< The Tempo output's 0, in BPM.
constexpr double kTempoHigh = 200.0; //!< Its 1.
constexpr double kSharpness = 5.0;   //!< The exponential pulse falls to e^-5 before it's cut to 0.

auto PulseValue(const model::BeatParams& params, const BeatState& state) -> float
{
    const double fallSeconds = params.decayBeats * state.beatSeconds;
    const double x = state.secondsSinceBeat / fallSeconds;
    const float height = params.followStrength ? state.strength : 1.f;

    return height * PulseShapeAt(params.shape, x);
}

auto TempoValue(const BeatState& state) -> float
{
    if (state.bpm <= 0.0)
        return 0.f;

    const double spread = (state.bpm - kTempoLow) / (kTempoHigh - kTempoLow);
    return static_cast<float>(std::clamp(spread, 0.0, 1.0));
}

} // namespace

auto LeadSeconds(const model::BeatParams& params, std::optional<double> measuredLatencyMs) -> double
{
    const double ms =
        params.measuredLead ? measuredLatencyMs.value_or(kDefaultLeadMs) : params.leadMs;
    return ms / 1000.0;
}

auto PulseShapeAt(model::PulseShape shape, double x) -> float
{
    const bool falling = x >= 0.0 && x < 1.0;

    if (!falling)
        return 0.f;

    switch (shape)
    {
        case model::PulseShape::Exponential: {
            const double floor = std::exp(-kSharpness);
            return static_cast<float>((std::exp(-kSharpness * x) - floor) / (1.0 - floor));
        }
        case model::PulseShape::Linear:
            return static_cast<float>(1.0 - x);
        case model::PulseShape::Gate:
            return 1.f;
    }

    return 0.f;
}

auto BeatOutputValue(const model::BeatParams& params, const BeatState& state) -> float
{
    switch (params.output)
    {
        case model::BeatOutput::Pulse:
            return PulseValue(params, state);
        case model::BeatOutput::Phase:
            return static_cast<float>(state.phase);
        case model::BeatOutput::Tempo:
            return TempoValue(state);
    }

    return 0.f;
}

} // namespace gv::engine
