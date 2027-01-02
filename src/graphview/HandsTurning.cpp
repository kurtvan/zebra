// Turning nodes: all of them, or those at the ends of the picked wires. See Hands.hpp.

#include "graphview/Hands.hpp"

#include "graphview/Timing.hpp"

#include <cmath>

namespace gv::graphview {

// --- All of them ---------------------------------------------------------------------------------

auto Hands::SideShown() const -> Side
{
    constexpr int kSides = 4;
    const int quarters = static_cast<int>(std::lround(m_turnGoal)) % kSides;
    return static_cast<Side>((quarters + kSides) % kSides);
}

void Hands::TurnTo(float quarters)
{
    if (m_holding != Holding::Wire)
        PutBack(); // what was held may be round the back soon

    m_turnGoal = quarters;
    m_turnSpeed = std::abs(m_turnGoal - m_turned) / kTurnSeconds;
}

void Hands::TurnAll(int quarters)
{
    m_turnedLevel = LevelHere();
    TurnTo(m_turnGoal + static_cast<float>(quarters));
}

void Hands::PoseTurn(float quarters)
{
    m_turnedLevel = LevelHere();
    m_turned = m_turnGoal = quarters;
    HoldNodes();
}

/// At once, for leaving the level they're turned on.
void Hands::FaceFront()
{
    PutBack();
    m_turned = m_turnGoal = 0.0f;
    m_ownTurns.clear();
    m_turnedFor.clear();
    m_turnsEnds = false;
    HoldNodes();
}

/// In even steps, and once there, counting from the front again: four quarters are none.
void Hands::StepTurn(float seconds)
{
    StepTurns(m_ownTurns, seconds);

    constexpr float kRound = 4.0f;
    const float left = m_turnGoal - m_turned;
    const float step = m_turnSpeed * seconds;
    if (std::abs(left) > step + 0.001f)
    {
        m_turned += std::copysign(step, left);
        return;
    }

    m_turned = m_turnGoal = std::fmod(m_turnGoal, kRound);
}

// --- Those at the ends of the picked wires -------------------------------------------------------

void Hands::TurnEnds()
{
    const bool hasWires = !WiresHere(m_picks.wires).empty();
    if (m_holding == Holding::Nothing && hasWires)
        m_turnsEnds = !m_turnsEnds;
}

/// Only when what's to be turned has changed: from then on they turn with all the others.
void Hands::TurnEndsOfPicked()
{
    const int here = LevelHere();
    const bool isAnyTurned = m_turned != 0.0f || !m_ownTurns.empty();
    if (isAnyTurned && here != m_turnedLevel)
        return; // the view has left that level: Step brings the fronts back

    const std::vector<WireSeen> wires =
        m_turnsEnds ? WiresHere(m_picks.wires) : std::vector<WireSeen>{};
    if (wires.empty() && m_turnedFor.empty())
        return;

    const Level& level = m_graph.levels[static_cast<std::size_t>(here)];
    std::vector<int> places;
    std::vector<PinName> ends;
    for (const WireSeen& seen : wires)
    {
        const Wire& wire = level.wires[static_cast<std::size_t>(seen.place)];
        places.push_back(seen.place);
        ends.push_back(seen.into);
        ends.push_back(NameOf(m_graph, here, Pin{wire.from, wire.fromRow, false}));
    }
    if (ends == m_turnedFor)
        return;

    AimTurns(m_ownTurns, here, SidesForWires(level, places), m_turnGoal);
    m_turnedLevel = here;
    m_turnedFor = std::move(ends);
}

} // namespace gv::graphview
