// Follows Number wires from where a number is made to the sliders it moves. See Signals.hpp.

#include "graphview/Signals.hpp"

#include "graphview/Face.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace gv::graphview {

namespace {

constexpr double kBeatsPerSecond = 124.0 / 60.0;

/// A Number wire into a slider.
struct Mover {
    const Wire* wire{nullptr};
    Setting* setting{nullptr};
    bool isDone{false};
};

auto MoversOn(Graph& graph, const Level& level) -> std::vector<Mover>
{
    std::vector<Mover> movers;
    for (const Wire& wire : level.wires)
    {
        const Node& to = level.nodes[static_cast<std::size_t>(wire.to)];
        const Row& row = to.rows[static_cast<std::size_t>(wire.toRow)];
        if (row.hasAmount)
            movers.push_back({&wire, &graph.settings[static_cast<std::size_t>(row.setting)]});
    }
    return movers;
}

/// 0: there's no LFO.
auto LfoRateIn(const Graph& graph) -> float
{
    for (const Level& level : graph.levels)
    {
        const auto lfo = std::ranges::find(level.nodes, Gives::Lfo, &Node::gives);
        if (lfo != level.nodes.end())
            return SliderNow(graph, *lfo, 0);
    }
    return 0.0f;
}

struct Signal {
    float value{0.0f}; //!< 0..1.
    bool isOnBeat{false};
};

/// The number a wire brings. None: nothing is plugged in that makes one.
auto SignalFrom(const Graph& graph, const Level& level, const Wire& wire) -> std::optional<Signal>
{
    const Node& from = level.nodes[static_cast<std::size_t>(wire.from)];
    if (wire.fromRow >= 0)
    {
        const int passedOn = from.rows[static_cast<std::size_t>(wire.fromRow)].setting;
        if (passedOn < 0)
            return std::nullopt;

        const Setting& setting = graph.settings[static_cast<std::size_t>(passedOn)];
        return Signal{ShareOf(setting, setting.now), setting.isOnBeat};
    }

    if (from.gives == Gives::Lfo)
        return Signal{LfoNow(graph)};
    if (from.gives == Gives::Band)
        return Signal{BeatAt(graph.seconds) * SliderNow(graph, from, 0), true};
    return std::nullopt;
}

/// Moves one slider, once those on the node its number comes from have been moved.
void MoveOne(const Graph& graph, const Level& level, std::vector<Mover>& movers, Mover& mover)
{
    if (mover.isDone)
        return;

    mover.isDone = true;
    for (Mover& before : movers)
    {
        if (before.wire->to == mover.wire->from)
            MoveOne(graph, level, movers, before);
    }

    const std::optional<Signal> signal = SignalFrom(graph, level, *mover.wire);
    if (!signal)
        return;

    Setting& setting = *mover.setting;
    const float by = (signal->value - 0.5f) * setting.amount * (setting.high - setting.low);
    setting.now = std::clamp(setting.value + by, setting.low, setting.high);
    setting.isMoved = true;
    setting.isOnBeat = signal->isOnBeat;
}

} // namespace

auto BeatAt(double seconds) -> float
{
    const double beats = seconds * kBeatsPerSecond;
    const double since = beats - std::floor(beats);
    return static_cast<float>(std::pow(1.0 - since, 2.5));
}

auto HitAt(double seconds) -> int
{
    return static_cast<int>(std::floor(seconds * kBeatsPerSecond));
}

auto SliderNow(const Graph& graph, const Node& node, int which) -> float
{
    int slider = 0;
    for (const Row& row : node.rows)
    {
        if (row.setting < 0)
            continue;
        if (slider == which)
            return graph.settings[static_cast<std::size_t>(row.setting)].now;

        ++slider;
    }
    return 0.0f;
}

auto LfoNow(const Graph& graph) -> float
{
    return static_cast<float>(0.5 + 0.5 * std::sin(graph.lfoTurns * 6.283185307));
}

void MoveSettings(Graph& graph, double seconds)
{
    // Counted up, so changing the rate changes its speed and not where it is.
    graph.lfoTurns += static_cast<double>(LfoRateIn(graph)) * (seconds - graph.seconds);
    graph.seconds = seconds;

    for (Setting& setting : graph.settings)
    {
        setting.now = setting.value;
        setting.isMoved = setting.isOnBeat = false;
    }

    // A group's level comes before its inside, so what it passes on is already known.
    for (const Level& level : graph.levels)
    {
        std::vector<Mover> movers = MoversOn(graph, level);
        for (Mover& mover : movers)
            MoveOne(graph, level, movers, mover);
    }
}

} // namespace gv::graphview
