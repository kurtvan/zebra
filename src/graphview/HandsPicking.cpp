// Picking nodes and wires, and what's asked for them. See Hands.hpp.

#include "graphview/Hands.hpp"

namespace gv::graphview {

// --- By name -------------------------------------------------------------------------------------

void Hands::Pick(const std::optional<NodeName>& name)
{
    if (name == PickedName())
        return;

    m_picked = name ? FindNode(m_graph, *name) : Picked{};
    m_pickedWire.reset();
}

auto Hands::PickedName() const -> std::optional<NodeName>
{
    return m_picked.node >= 0 ? std::optional(NameOf(m_graph, m_picked)) : std::nullopt;
}

// --- What's picked, as it's seen -----------------------------------------------------------------

auto Hands::PickedWire() const -> std::optional<WireSeen>
{
    const std::optional<PinOnLevel> into =
        m_pickedWire ? PinNamed(m_graph, *m_pickedWire) : std::nullopt;
    if (!into)
        return std::nullopt;

    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const Level& level = m_graph.levels[static_cast<std::size_t>(into->level)];
    const int wire = WireInto(level, into->pin);
    const bool isHere = into->level == LevelInHand(placed).level;
    return wire >= 0 && isHere ? std::optional(WireSeen{wire, *m_pickedWire}) : std::nullopt;
}

void Hands::ShowPicked()
{
    if (m_picked.node < 0)
        return;

    PutBack();
    m_view.Fly(LookAtNode(m_graph, m_view, m_picked));
}

void Hands::ShowPickedIfHidden()
{
    if (m_picked.node < 0)
        return;

    const Node& node = m_graph.levels[static_cast<std::size_t>(m_picked.level)]
                           .nodes[static_cast<std::size_t>(m_picked.node)];
    const Mat4 body = SettledFrame(m_graph, m_picked.level) * BodyOnLevel(node);
    const Pointer title = InWindow(PointAt(body, TitleAt(node)));
    const bool isSeen = Contains({0.0f, 0.0f, m_width, m_height}, title);
    if (!isSeen)
        ShowPicked();
}

// --- By clicks -----------------------------------------------------------------------------------

/// Or nothing, if there's none.
void Hands::PickWireAt(Pointer at)
{
    const std::optional<WireSeen> wire = WireUnder(at);
    m_picked = {};
    m_pickedWire = wire ? std::optional(wire->into) : std::nullopt;
}

auto Hands::WireUnder(Pointer at) -> std::optional<WireSeen>
{
    constexpr float kReach = 6.0f; // points
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    const bool isCovered =
        IsOnSigns(at) || PinUnder(level, at) || NodeUnder(m_graph, level, SightAt(at)).node >= 0;
    if (isCovered)
        return std::nullopt;

    const auto onWires = [&](float across, float up) {
        const Ray sight = SightAt({at.x + across, at.y + up});
        return OnPlane(RayIn(Undone(level.frame), sight), kWirePlane);
    };
    const Vec3 from = onWires(-kReach, -kReach);
    const Vec3 to = onWires(kReach, kReach);
    const std::vector<WireSeen> found = WiresThrough({from.x, from.y, to.x, to.y});
    return found.empty() ? std::nullopt : std::optional(found.front());
}

// --- What's asked for it -------------------------------------------------------------------------

void Hands::DeletePicked()
{
    if (m_holding != Holding::Nothing)
        return;

    const std::optional<WireSeen> wire = PickedWire();
    if (wire)
    {
        m_wishes.push_back(DeleteWireWish{wire->into});
        return;
    }

    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const bool isHere = m_picked.node >= 0 && m_picked.level == LevelInHand(placed).level;
    if (isHere)
        m_wishes.push_back(
            DeleteNodeWish{NameOf(m_graph, m_picked.level, Pin{m_picked.node}).node});
}

} // namespace gv::graphview
