// From settings and wires to the figures on the displays. See Figures.hpp.

#include "graphview/Figures.hpp"

#include "graphview/Face.hpp"
#include "graphview/Signals.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace gv::graphview {

namespace {

constexpr float kTurn = 6.28318531f;

/// Where one of the sliders is on the node whose screen it is, counted from the top.
auto SliderNow(const Graph& graph, const ScreenShown& shown, int which) -> float
{
    const Level& level = graph.levels[static_cast<std::size_t>(shown.level)];
    return SliderNow(graph, level.nodes[static_cast<std::size_t>(shown.node)], which);
}

/// 0..1, always the same for the same two whole numbers.
auto Scattered(int one, int other) -> float
{
    auto mixed = static_cast<std::uint32_t>(one) * 0x9E3779B1u;
    mixed ^= static_cast<std::uint32_t>(other) * 0x85EBCA77u;
    mixed = (mixed ^ (mixed >> 15)) * 0x2C1B3C6Du;
    mixed = (mixed ^ (mixed >> 12)) * 0x297A2D39u;
    return static_cast<float>((mixed ^ (mixed >> 15)) >> 8) / 16777216.0f;
}

/// The biggest amount, either way, among the sliders a node's own output is wired to.
auto LargestAmountFrom(const Graph& graph, const Level& level, int node) -> float
{
    float largest = 0.0f;
    for (const Wire& wire : level.wires)
    {
        const Node& to = level.nodes[static_cast<std::size_t>(wire.to)];
        const Row& row = to.rows[static_cast<std::size_t>(wire.toRow)];
        if (wire.from != node || wire.fromRow >= 0 || !row.hasAmount)
            continue;

        const Setting& moved = graph.settings[static_cast<std::size_t>(row.setting)];
        largest = std::max(largest, std::abs(moved.amount));
    }
    return largest;
}

/// -1..1: straight lines between scattered heights, one at each whole `at`.
auto RidgeAt(float at, int octave) -> float
{
    const int before = static_cast<int>(std::floor(at));
    const float height =
        Mix(Scattered(before, octave), Scattered(before + 1, octave), at - std::floor(at));
    return height * 2.0f - 1.0f;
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

auto LfoFigure::HeightAt(float across) const -> float
{
    const double at = turns + static_cast<double>((across - 0.5f) * waves);
    return static_cast<float>(std::sin((at - std::floor(at)) * static_cast<double>(kTurn)));
}

auto LfoFigureOf(const Graph& graph, const ScreenShown& lfo) -> LfoFigure
{
    constexpr float kSecondsAcross = 6.0f;
    constexpr float kFlattest = 0.12f; // so it can still be seen to be a wave
    const Level& level = graph.levels[static_cast<std::size_t>(lfo.level)];
    const float amount = LargestAmountFrom(graph, level, lfo.node);
    return {.waves = SliderNow(graph, lfo, 0) * kSecondsAcross,
            .tall = Mix(kFlattest, 1.0f, amount),
            .turns = graph.lfoTurns};
}

auto BandFigureOf(const Graph& graph, const ScreenShown& band) -> BandFigure
{
    constexpr float kShortest = 0.25f; // of the tallest bar
    const float beat = BeatAt(graph.seconds);
    const int hit = HitAt(graph.seconds);
    const int loudest = static_cast<int>(Scattered(hit, -1) * BandFigure::kBars);

    BandFigure figure{.level = SliderNow(graph, band, 0)};
    for (int bar = 0; bar < BandFigure::kBars; ++bar)
    {
        const float share = bar == loudest ? 1.0f : Mix(kShortest, 1.0f, Scattered(hit, bar));
        figure.bars[static_cast<std::size_t>(bar)] = beat * share;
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

auto ContrastFigureOf(const Graph& graph, const ScreenShown& contrast) -> ContrastFigure
{
    // Contrast c makes a grey t into (t - middle) x c + middle, so 1/c of the greys are left.
    return {.greyHalf = std::min(0.5f / SliderNow(graph, contrast, 0), 1.0f)};
}

auto OctavesFigure::ShareOfOctave(int which) const -> float
{
    return std::clamp(count - static_cast<float>(which), 0.0f, 1.0f);
}

auto OctavesFigure::HeightAt(float across) const -> float
{
    // Real octaves halve each time. Then the last ones would be too narrow and too low to be seen
    // on a display this small, so here they shrink more slowly.
    constexpr float kNarrower = 1.7f;
    constexpr float kLower = 0.78f;
    const float mountain = std::max(1.0f - std::abs(across * 2.0f - 1.0f), 0.0f);

    float bumps = 0.0f;
    float cells = 4.0f;
    float size = 0.3f;
    for (int octave = 1; octave < kMost; ++octave)
    {
        bumps += ShareOfOctave(octave) * size * RidgeAt(across * cells, octave);
        cells *= kNarrower;
        size *= kLower;
    }
    // Its feet stay on the ground.
    const float height = mountain * 0.8f + bumps * std::sqrt(mountain);
    return std::clamp(height, mountain * 0.25f, 1.0f);
}

auto OctavesFigureOf(const Graph& graph, const ScreenShown& octaves) -> OctavesFigure
{
    return {.count = SliderNow(graph, octaves, 0)};
}

auto SoundAt(double seconds, float across) -> float
{
    const auto now = static_cast<float>(std::fmod(seconds, static_cast<double>(kTurn)));
    float wave = 0.0f;
    for (int i = 1; i < 6; ++i)
    {
        const auto times = static_cast<float>(i);
        wave += std::sin(across * 19.0f * times + now * (3.0f + times * 2.0f)) / times;
    }
    return std::clamp(0.5f * wave * (0.45f + 0.55f * BeatAt(seconds)), -1.0f, 1.0f);
}

} // namespace gv::graphview
