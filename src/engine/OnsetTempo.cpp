// The tempo and the beats' phase from an onset envelope, by autocorrelation (OnsetTempo.hpp).

#include "engine/OnsetTempo.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

namespace gv::engine {

namespace {

constexpr int kBeatsCompared = 4; //!< A guess compares the envelope 1, 2, 3 and 4 beats on.
/// The share of the envelope that must still overlap itself four of the slowest beats on.
constexpr double kLeastOverlap = 1.0 / 3.0;
constexpr double kLagStep = 0.25;   //!< Frames between the beat lengths tried.
constexpr double kOffsetStep = 0.5; //!< Frames between the beat positions tried.

/// The envelope minus its mean, so a lag scores by what rises and falls together.
auto Centre(std::span<const float> envelope) -> std::vector<double>
{
    const double total = std::accumulate(envelope.begin(), envelope.end(), 0.0);
    const double mean = total / static_cast<double>(envelope.size());
    std::vector<double> centred(envelope.begin(), envelope.end());

    for (double& value : centred)
        value -= mean;

    return centred;
}

/// The envelope's autocorrelation at each whole lag up to `longestLag`, 1 at lag 0; empty if the
/// envelope is flat.
auto Autocorrelate(std::span<const float> envelope, size_t longestLag) -> std::vector<double>
{
    const std::vector<double> centred = Centre(envelope);
    std::vector<double> correlation(longestLag + 1, 0.0);

    for (size_t lag = 0; lag <= longestLag; ++lag)
    {
        const size_t overlap = centred.size() - lag;

        for (size_t i = 0; i < overlap; ++i)
            correlation[lag] += centred[i] * centred[i + lag];

        correlation[lag] /= static_cast<double>(overlap);
    }

    const double atZero = correlation[0];

    if (atZero <= 1e-12)
        return {};

    for (double& value : correlation)
        value /= atZero;

    return correlation;
}

/// `values` at a fractional index, between its neighbours; 0 past either end.
auto Interpolate(std::span<const double> values, double at) -> double
{
    const auto below = static_cast<size_t>(std::floor(at));

    if (at < 0.0 || below + 1 >= values.size())
        return 0.0;

    const double along = at - static_cast<double>(below);
    return values[below] * (1.0 - along) + values[below + 1] * along;
}

/// How alike the envelope is to itself 1 to kBeatsCompared lags of `lag` frames later, on average.
auto ScoreLag(std::span<const double> correlation, double lag) -> double
{
    double total = 0.0;

    for (int beat = 1; beat <= kBeatsCompared; ++beat)
        total += Interpolate(correlation, lag * beat);

    return total / kBeatsCompared;
}

/// The lag between `lag` and its neighbours kLagStep either side where a parabola through their
/// scores peaks: a finer beat length than the steps tried.
auto RefineLag(std::span<const double> correlation, double lag) -> double
{
    const double before = ScoreLag(correlation, lag - kLagStep);
    const double at = ScoreLag(correlation, lag);
    const double after = ScoreLag(correlation, lag + kLagStep);
    const double curve = before - 2.0 * at + after;

    if (curve >= 0.0)
        return lag; // not a peak

    return lag + kLagStep * 0.5 * (before - after) / curve;
}

/// The envelope's strength `offset` frames before its last frame and every `lag` before that, on
/// average.
auto ScoreOffset(std::span<const double> envelope, double offset, double lag) -> double
{
    const double last = static_cast<double>(envelope.size() - 1);
    double total = 0.0;
    int beats = 0;

    for (double at = last - offset; at >= 0.0; at -= lag)
    {
        total += Interpolate(envelope, at);
        ++beats;
    }

    return beats > 0 ? total / beats : 0.0;
}

} // namespace

auto GuessTempo(std::span<const float> envelope,
                double framesPerSecond,
                double shortestBeat,
                double longestBeat) -> TempoGuess
{
    const double shortestLag = shortestBeat * framesPerSecond;
    const double longestLag = longestBeat * framesPerSecond;
    const double furthestLag = longestLag * kBeatsCompared;
    const auto frames = static_cast<double>(envelope.size());
    const bool longEnough = frames - furthestLag >= kLeastOverlap * frames;

    if (!longEnough)
        return {};

    const auto correlation =
        Autocorrelate(envelope, static_cast<size_t>(std::ceil(furthestLag)) + 1);

    if (correlation.empty())
        return {};

    double bestLag = shortestLag;
    double bestScore = -1.0;

    for (double lag = shortestLag; lag <= longestLag; lag += kLagStep)
    {
        const double score = ScoreLag(correlation, lag);

        if (score <= bestScore)
            continue;

        bestScore = score;
        bestLag = lag;
    }

    const double refinedLag = RefineLag(correlation, bestLag);
    return {refinedLag / framesPerSecond, std::max(0.0, bestScore)};
}

auto FindLastBeat(std::span<const float> envelope, double framesPerSecond, double beatSeconds)
    -> double
{
    const double lag = beatSeconds * framesPerSecond;
    const std::vector<double> values(envelope.begin(), envelope.end());
    double bestOffset = 0.0;
    double bestScore = -1.0;

    for (double offset = 0.0; offset < lag; offset += kOffsetStep)
    {
        const double score = ScoreOffset(values, offset, lag);

        if (score <= bestScore)
            continue;

        bestScore = score;
        bestOffset = offset;
    }

    return bestOffset / framesPerSecond;
}

} // namespace gv::engine
