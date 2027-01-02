// Which nodes turn for the picked wires, and how far. See WireTurns.hpp.

#include "graphview/WireTurns.hpp"

#include "graphview/Timing.hpp"

#include <algorithm>
#include <cmath>

namespace gv::graphview {

namespace {

constexpr float kRound = 4.0f; // quarters

void TurnTowards(OwnTurn& turn, float goal)
{
    turn.goal = turn.quarters + std::remainder(goal - turn.quarters, kRound);
    turn.speed = std::abs(turn.goal - turn.quarters) / kTurnSeconds;
}

auto FindTurn(std::vector<OwnTurn>& turns, const Picked& node) -> OwnTurn&
{
    const auto found = std::ranges::find(turns, node, &OwnTurn::node);
    return found != turns.end() ? *found : turns.emplace_back(OwnTurn{.node = node});
}

/// In an even step. Returns whether it's with the others again.
auto StepOne(OwnTurn& turn, float seconds) -> bool
{
    const float left = turn.goal - turn.quarters;
    const float step = turn.speed * seconds;
    if (std::abs(left) > step + 0.001f)
    {
        turn.quarters += std::copysign(step, left);
        return false;
    }

    turn.quarters = turn.goal;
    return std::abs(std::remainder(turn.goal, kRound)) < 0.001f;
}

} // namespace

auto SidesForWires(const Level& level, const std::vector<int>& wires) -> std::vector<NodeSide>
{
    std::vector<NodeSide> sides;
    const auto show = [&](int node, Side side) {
        const bool isThere = std::ranges::find(sides, node, &NodeSide::node) != sides.end();
        if (!isThere)
            sides.push_back({node, side});
    };

    for (const int wire : wires) // first, so they win
        show(level.wires[static_cast<std::size_t>(wire)].to, Side::Inputs);
    for (const int wire : wires)
        show(level.wires[static_cast<std::size_t>(wire)].from, Side::Outputs);
    return sides;
}

void AimTurns(std::vector<OwnTurn>& turns,
              int level,
              const std::vector<NodeSide>& sides,
              float turnOfAll)
{
    for (OwnTurn& turn : turns)
        TurnTowards(turn, 0.0f);

    for (const NodeSide& wanted : sides)
    {
        const float quarters = static_cast<float>(wanted.side);
        TurnTowards(FindTurn(turns, {level, wanted.node}), quarters - turnOfAll);
    }
}

void StepTurns(std::vector<OwnTurn>& turns, float seconds)
{
    std::erase_if(turns, [&](OwnTurn& turn) { return StepOne(turn, seconds); });
}

auto TurnOf(const std::vector<OwnTurn>& turns, const Picked& node) -> float
{
    const auto found = std::ranges::find(turns, node, &OwnTurn::node);
    return found != turns.end() ? found->quarters : 0.0f;
}

auto FindAgain(const Graph& was, const std::vector<OwnTurn>& turns, const Graph& now)
    -> std::vector<OwnTurn>
{
    std::vector<OwnTurn> found;
    for (const OwnTurn& turn : turns)
    {
        OwnTurn same = turn;
        same.node = FindAgain(was, turn.node, now);
        if (same.node.node >= 0)
            found.push_back(same);
    }
    return found;
}

} // namespace gv::graphview
