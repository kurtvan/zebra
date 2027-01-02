// From samples and settings to the figures on the displays. See Figures.hpp.

#include "graphview/Figures.hpp"

#include "graphview/Signals.hpp"

#include <algorithm>
#include <cmath>

namespace gv::graphview {

namespace {

constexpr float kTurn = 6.28318531f;

/// Where one of the sliders is on the node whose screen it is, counted from the top.
auto SliderNow(const Graph& graph, const ScreenShown& shown, int which) -> float
{
    const Level& level = graph.levels[static_cast<std::size_t>(shown.level)];
    return SliderNow(graph, level.nodes[static_cast<std::size_t>(shown.node)], which);
}

} // namespace

auto ScreenShownBy(const Graph& graph, int level, int node) -> ScreenShown
{
    const Level& on = graph.levels[static_cast<std::size_t>(level)];
    const Node& shown = on.nodes[static_cast<std::size_t>(node)];
    if (shown.IsGroup() && shown.showsInside >= 0)
        return ScreenShownBy(graph, shown.inside, shown.showsInside);

    return {shown.screen, level, node};
}

auto SamplesOf(const Graph& graph, const ScreenShown& shown) -> std::span<const float>
{
    const Level& level = graph.levels[static_cast<std::size_t>(shown.level)];
    return level.nodes[static_cast<std::size_t>(shown.node)].samples;
}

auto PeakAged(std::span<const float> samples, int newest, int oldest) -> std::optional<float>
{
    const int count = static_cast<int>(samples.size());
    if (newest >= count)
        return std::nullopt;

    const int past = std::min(std::max(oldest, newest + 1), count);
    const auto from = samples.begin() + (count - past);
    const auto to = samples.begin() + (count - newest);
    return *std::max_element(from, to);
}

auto BandFigureOf(std::span<const float> samples) -> BandFigure
{
    BandFigure figure;
    for (int bar = 0; bar < BandFigure::kBars; ++bar)
    {
        const int newest = (BandFigure::kBars - 1 - bar) * BandFigure::kSamplesPerBar;
        figure.bars[static_cast<std::size_t>(bar)] =
            PeakAged(samples, newest, newest + BandFigure::kSamplesPerBar);
    }
    return figure;
}

auto LightFigure::ShadowLength() const -> float
{
    return std::hypot(shadowAcross, shadowAway);
}

auto LightFigureOf(const Graph& graph, const ScreenShown& light) -> LightFigure
{
    constexpr float kBlocksAtHalf = 1.5f; // a shadow this many blocks long is drawn half as long
                                          // as the longest there's room for
    const float turn = SliderNow(graph, light, 0) / 360.0f * kTurn;
    const float tilt = SliderNow(graph, light, 1) / 360.0f * kTurn;

    const float blocks = 1.0f / std::tan(tilt);
    const float length = blocks / (blocks + kBlocksAtHalf);
    return {.across = SliderNow(graph, light, 0) / 180.0f,
            .up = SliderNow(graph, light, 1) / 90.0f,
            .shadowAcross = -std::sin(turn) * length,
            .shadowAway = -std::cos(turn) * length,
            .isInFront = std::cos(turn) > 0.0f};
}

} // namespace gv::graphview
