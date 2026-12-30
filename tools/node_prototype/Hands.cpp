// Clicks, drags and flights. See Hands.hpp.

#include "Hands.hpp"

#include "Trail.hpp"

#include <algorithm>

namespace gv::prototype {

namespace {

constexpr float kRadiansPerPoint = 0.0075f;
constexpr float kMostTurn = 1.35f;
constexpr float kMostTip = 0.7f;
constexpr float kMostLean = 0.7f;

auto Contains(const Rect& box, Pointer at) -> bool
{
    return at.x >= box.left && at.x <= box.right && at.y >= box.bottom && at.y <= box.top;
}

} // namespace

Hands::Hands(Graph& graph, View& view)
    : m_graph(graph)
    , m_view(view)
{
}

void Hands::SetWindow(float width, float height)
{
    m_width = width;
    m_height = height;
    m_view.SetShape(width / height);
}

auto Hands::LevelHere() const -> int
{
    return LevelInHand(PlaceNodes(m_graph, m_view)).level;
}

auto Hands::SightAt(Pointer at) const -> Ray
{
    return m_view.Sight(at.x / m_width * 2.0f - 1.0f, at.y / m_height * 2.0f - 1.0f);
}

auto Hands::Held() -> Node&
{
    Level& level = m_graph.levels[static_cast<std::size_t>(m_held.level)];
    return level.nodes[static_cast<std::size_t>(m_held.node)];
}

void Hands::ShowSide(Side side)
{
    Release(); // what was held may be round the back now
    m_side = side;
    TurnNodes(m_graph.levels[static_cast<std::size_t>(m_turnedLevel)], side);
}

void Hands::TurnAll(int quarters)
{
    constexpr int kSides = 4;
    m_turnedLevel = LevelHere();
    ShowSide(static_cast<Side>((static_cast<int>(m_side) + quarters + kSides) % kSides));
}

void Hands::Open(int level)
{
    ShowSide(Side::Front);
    m_view.Fly(LookAtLevel(m_graph, m_view, level));
}

void Hands::ShowAll()
{
    m_view.Fly(LookAtLevel(m_graph, m_view, LevelHere()));
}

void Hands::GoUp()
{
    if (m_side != Side::Front)
    {
        ShowSide(Side::Front);
        return;
    }

    const int parent = m_graph.levels[static_cast<std::size_t>(LevelHere())].parent;
    Open(std::max(parent, 0));
}

auto Hands::ClickTrail(Pointer at) -> bool
{
    for (const TrailStep& step : TrailTo(m_graph, LevelHere(), m_height))
    {
        if (!Contains(step.box, at))
            continue;

        Open(step.level);
        return true;
    }
    return false;
}

void Hands::PressLeft(Pointer at, int clicks)
{
    m_pointer = m_pressedAt = at;
    if (Contains(TurnButton(m_width), at))
    {
        TurnAll(1);
        return;
    }
    if (ClickTrail(at))
        return;

    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    const Hit hit = NodeUnder(m_graph, level, SightAt(at));
    m_picked = {hit.node >= 0 ? level.level : -1, hit.node};
    m_held = m_picked;
    if (hit.node < 0)
    {
        m_holding = Holding::Canvas;
        return;
    }

    TakeNode(level, hit, clicks);
}

/// Pressed on a node: slides the slider there, opens a group, or gets ready to drag.
void Hands::TakeNode(const PlacedLevel& level, const Hit& hit, int clicks)
{
    const Node& node = Held();
    const bool hasSliders =
        ShowsSliders(level.nodes[static_cast<std::size_t>(hit.node)]) && hit.IsOnFront(node);
    m_row = hasSliders ? SliderUnder(node, hit.onFace) : -1;
    if (m_row >= 0)
    {
        m_holding = Holding::Slider;
        SlideTo(m_pointer);
        return;
    }

    if (clicks == 2 && node.IsGroup())
    {
        Open(node.inside);
        return;
    }

    m_holding = Holding::Node;
    const Ray onLevel = RayIn(Undone(level.frame), SightAt(m_pointer));
    m_grabbedAt = OnPlane(onLevel, kHalfThickness) - node.centre;
}

void Hands::PressRight(Pointer at)
{
    m_pointer = m_pressedAt = at;
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    const Hit hit = NodeUnder(m_graph, level, SightAt(at));
    m_held = {level.level, hit.node};
    m_holding = hit.node >= 0 ? Holding::NodeTurn : Holding::ViewTurn;
}

void Hands::SlideTo(Pointer at)
{
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    if (level.level != m_held.level)
        return;

    const Node& node = Held();
    const Mat4& body = level.nodes[static_cast<std::size_t>(m_held.node)].body;
    const Vec3 onFace = OnPlane(RayIn(Undone(body), SightAt(at)), node.half.z);
    const int place = node.rows[static_cast<std::size_t>(m_row)].setting;
    Setting& setting = m_graph.settings[static_cast<std::size_t>(place)];
    setting.value = ValueAt(node, m_row, setting, onFace.x);
}

void Hands::Move(Pointer to)
{
    const float across = to.x - m_pointer.x;
    const float up = to.y - m_pointer.y;
    m_pointer = to;

    if (m_holding == Holding::Canvas)
        m_view.Pan(across / m_height, up / m_height);
    else if (m_holding == Holding::Slider)
        SlideTo(to);
    else if (m_holding == Holding::Node)
    {
        const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
        const PlacedLevel& level = LevelInHand(placed);
        if (level.level != m_held.level)
            return;

        Node& node = Held();
        const Vec3 onLevel = OnPlane(RayIn(Undone(level.frame), SightAt(to)), kHalfThickness);
        node.centre = onLevel - m_grabbedAt;
        node.centre.z = 0.0f;
    }
}

void Hands::Release()
{
    m_holding = Holding::Nothing;
}

void Hands::Zoom(float factor)
{
    // Not so far out that the scene is lost, nor so close that one node fills the window.
    const PlacedLevel here = LevelInHand(PlaceNodes(m_graph, m_view));
    const float furthest = LookAtLevel(m_graph, m_view, 0).distance * 1.5f;
    const float closest = m_view.DistanceFor(200.0f, 125.0f) * ScaleOf(here.frame);
    // It can be closer already, having slid out of a group sideways. Then it stays: never
    // backwards.
    const float now = m_view.Now().distance;
    const float nearest = std::min(closest, now);
    const float distance = std::clamp(now / factor, nearest, std::max(furthest, now));
    m_view.Zoom(now / distance, m_pointer.x / m_width * 2.0f - 1.0f,
                m_pointer.y / m_height * 2.0f - 1.0f);
}

void Hands::Scroll(float across, float up)
{
    m_view.Pan(across / m_height, up / m_height);
}

void Hands::HoldNode(Node& node, bool isHeld) const
{
    const bool isTurned = isHeld && m_holding == Holding::NodeTurn;
    const bool isLifted = isTurned || (isHeld && m_holding == Holding::Node);
    const float turn = (m_pointer.x - m_pressedAt.x) * kRadiansPerPoint;
    const float tip = (m_pressedAt.y - m_pointer.y) * kRadiansPerPoint;

    node.lift = isLifted ? 1.0f : 0.0f;
    node.turn = isTurned ? std::clamp(turn, -kMostTurn, kMostTurn) : 0.0f;
    node.tip = isTurned ? std::clamp(tip, -kMostTip, kMostTip) : 0.0f;
}

void Hands::Step(float seconds)
{
    if (m_holding == Holding::ViewTurn)
    {
        const float turn = (m_pointer.x - m_pressedAt.x) * kRadiansPerPoint;
        const float tip = (m_pressedAt.y - m_pointer.y) * kRadiansPerPoint;
        m_view.Hold(std::clamp(turn, -kMostLean, kMostLean),
                    std::clamp(tip, -kMostLean, kMostLean));
    }

    for (std::size_t level = 0; level < m_graph.levels.size(); ++level)
    {
        std::vector<Node>& nodes = m_graph.levels[level].nodes;
        for (std::size_t i = 0; i < nodes.size(); ++i)
        {
            const Picked here{static_cast<int>(level), static_cast<int>(i)};
            HoldNode(nodes[i], m_holding != Holding::Nothing && here == m_held);
        }
    }

    m_view.Step(seconds, DepthInHand(PlaceNodes(m_graph, m_view)));

    // Going in or out of a group brings the fronts back.
    if (m_side != Side::Front && LevelHere() != m_turnedLevel)
        ShowSide(Side::Front);
}

} // namespace gv::prototype
