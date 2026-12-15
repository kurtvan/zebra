// A beat's numbers: the pulse's shape and height, and the tempo spread over 0..1.

#include "engine/BeatPulse.hpp"

#include <algorithm>
#include <cmath>

namespace gv::engine {

namespace {

constexpr double kTempoLow = 60.0;   //!< The tempo's 0, in BPM.
constexpr double kTempoHigh = 200.0; //!< Its 1.
constexpr double kSharpness = 5.0;   //!< The exponential pulse falls to e^-5 before it's cut to 0.

} // namespace

auto LeadSeconds(std::optional<double> ownLeadMs, std::optional<double> measuredLatencyMs) -> double
{
    const double ms = ownLeadMs.value_or(measuredLatencyMs.value_or(kDefaultLeadMs));
    return ms / 1000.0;
}

auto PulseShapeAt(PulseShape shape, double x) -> float
{
    const bool falling = x >= 0.0 && x < 1.0;

    if (!falling)
        return 0.f;

    switch (shape)
    {
        case PulseShape::Exponential: {
            const double floor = std::exp(-kSharpness);
            return static_cast<float>((std::exp(-kSharpness * x) - floor) / (1.0 - floor));
        }
        case PulseShape::Linear:
            return static_cast<float>(1.0 - x);
        case PulseShape::Gate:
            return 1.f;
    }

    return 0.f;
}

auto PulseValue(const PulseSettings& settings, const BeatState& state) -> float
{
    const double fallSeconds = settings.decayBeats * state.beatSeconds;
    const double x = state.secondsSinceBeat / fallSeconds;
    const float height = settings.followStrength ? state.strength : 1.f;

    return height * PulseShapeAt(settings.shape, x);
}

auto TempoValue(const BeatState& state) -> float
{
    if (state.bpm <= 0.0)
        return 0.f;

    const double spread = (state.bpm - kTempoLow) / (kTempoHigh - kTempoLow);
    return static_cast<float>(std::clamp(spread, 0.0, 1.0));
}

} // namespace gv::engine
