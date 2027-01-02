#pragma once

// What a Number or Audio node's preview plots: the last few seconds of its value, kept per node
// (keyed by scene and node, like every preview, so two scenes' same-id nodes never share one). Pure,
// so it is tested without ImGui; the canvas only draws what it holds.

#include "model/Graph.hpp"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gv::thumbnails {

/// How a node's signal is drawn.
enum class SignalShape
{
    Graph, //!< A Number output: a line over the last few seconds.
    Meter, //!< An Audio node: its level now, as a bar.
};

/// How `node`'s preview draws its signal: a graph for a Number output, a meter for Audio In and
/// Band. Nullopt: the node has no signal to plot.
auto SignalShapeOf(const model::Node& node) -> std::optional<SignalShape>;

/// One graph in a Number node's preview: an output's value.
struct SignalSource {
    std::string output; //!< The output's name; "" for a node with one output.
    std::string key;    //!< Where its value is kept (model::SignalKey).
    auto operator==(const SignalSource&) const -> bool = default;
};

/// The graphs `node`'s preview shows, in pin order: one per Number output. An Audio node's meter
/// and a single-output node have one, keyed by the node's id.
auto SignalSourcesOf(const model::Node& node) -> std::vector<SignalSource>;

/// The lowest and highest value a plot spans.
struct PlotRange {
    float low{0.f};
    float high{1.f};
};

/// The range to plot `samples` over: 0 to 1 (what a Number is, by convention), widened to take in
/// a value outside it (a Sum of two LFOs reaches 2).
auto PlotRangeOf(const std::vector<float>& samples) -> PlotRange;

/// Where a level of 0 to 1 (RMS) sits on a meter's length, 0 to 1: a quiet sound fills more of it
/// than its RMS says, as it sounds.
auto MeterFill(float level) -> float;

/// `samples` as heights 0 to 1, as this shape of preview shows them: a meter's levels by MeterFill,
/// a graph's values over PlotRangeOf. One that isn't a number is 0.
auto PlotHeights(const std::vector<float>& samples, SignalShape shape) -> std::vector<float>;

/// The last few seconds of each node's value.
class SignalHistory
{
public:
    /// Seconds between samples: 60 a second, so every frame of a 60 fps editor adds one and a
    /// plot's line scrolls smoothly; a faster display doesn't scroll it faster.
    static constexpr double kSampleInterval = 1.0 / 60.0;
    /// Samples kept: about four seconds.
    static constexpr size_t kSampleCount = 240;
    /// The smallest change in a value that counts as it moving.
    static constexpr float kMoveEpsilon = 1e-4f;

    /// Notes `key`'s value at time `now` (seconds): a sample is added once kSampleInterval has
    /// passed since the last. Returns whether the value moved since the last sample.
    auto Record(const std::string& key, float value, double now) -> bool;

    /// `key`'s samples, oldest first (empty when none).
    [[nodiscard]] auto Samples(const std::string& key) const -> const std::vector<float>&;

    /// Forgets every key not in `keys`.
    void Keep(const std::vector<std::string>& keys);

    void Clear()
    {
        m_series.clear();
    }

private:
    struct Series {
        std::vector<float> samples;
        double sampledAt{0.0};
        float latest{0.f}; //!< The value at the last call, sampled or not.
    };

    std::map<std::string, Series> m_series;
};

} // namespace gv::thumbnails
