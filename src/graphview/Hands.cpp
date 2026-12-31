// Clicks, drags and flights. See Hands.hpp.

#include "graphview/Hands.hpp"

#include "graphview/Timing.hpp"
#include "graphview/Trail.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gv::graphview {

namespace {

constexpr float kRadiansPerPoint = 0.0075f;
constexpr float kMostTip = 0.7f;
constexpr float kMostLean = 0.7f;
/// A press that moves no further than this, in points, is a click: Dear ImGui's own.
constexpr float kSlip = 6.0f;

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

void Hands::SetWindow(float width, float height, float pixel)
{
    // A pane that's folded away has no shape, and dividing by it would lose the view for good.
    const bool hasSize = width > 0.0f && height > 0.0f;
    if (!hasSize)
        return;

    m_width = width;
    m_height = height;
    m_pixel = pixel;
    m_view.SetShape(width / height);
}

void Hands::Renew(Graph fresh)
{
    const auto findAgain = [&](const std::optional<SliderInHand>& slider) {
        return slider ? FindAgain(m_graph, *slider, fresh) : std::nullopt;
    };
    m_slider = findAgain(m_slider);
    m_typed = findAgain(m_typed);
    if (m_wire)
        m_wire = FindAgain(m_graph, *m_wire, fresh);
    if (m_node)
        m_node = FindAgain(m_graph, *m_node, fresh);

    const Picked held = FindAgain(m_graph, m_held, fresh);
    const bool isGone = (m_holding == Holding::NodeTurn && held.node < 0) ||
                        (m_holding == Holding::Slider && !m_slider) ||
                        (m_holding == Holding::Node && !m_node) ||
                        (m_holding == Holding::Wire && !m_wire);
    if (isGone)
        PutBack();
    if (m_node)
        PutInHand(fresh, *m_node); // first: the view goes by where nodes are

    m_picked = FindAgain(m_graph, m_picked, fresh);
    m_held = held;
    KeepViewOn(LevelHere(), m_graph, fresh);

    const int turned = FindLevelAgain(m_graph, m_turnedLevel, fresh);
    if (turned < 0)
        m_turned = m_turnGoal = 0.0f;
    m_turnedLevel = std::max(turned, 0);

    m_graph = std::move(fresh);
    m_lit.clear();
    HoldNodes();
}

/// The level being worked in may be elsewhere in its group now, or gone: then on the one it was on.
void Hands::KeepViewOn(int level, const Graph& before, const Graph& after)
{
    const int same = FindLevelAgain(before, level, after);
    if (same >= 0)
    {
        FollowLevel(SettledFrame(before, level), SettledFrame(after, same));
        return;
    }

    int around = level;
    while (FindLevelAgain(before, around, after) < 0)
        around = before.levels[static_cast<std::size_t>(around)].parent;
    m_view.Jump(LookAtLevel(after, m_view, FindLevelAgain(before, around, after)));
}

/// Goes with a level that has moved, so that it looks as if it hadn't.
void Hands::FollowLevel(const Mat4& was, const Mat4& now)
{
    if (was.at != now.at)
        m_view.Follow(now * Undone(was));
}

auto Hands::TakeWishes() -> std::vector<Wish>
{
    return std::exchange(m_wishes, {});
}

void Hands::SetTakers(const std::function<bool(const Pin&)>& takes)
{
    if (!m_wire)
        return;

    m_wire->takers.clear();
    const Level& level = m_graph.levels[static_cast<std::size_t>(m_wire->level)];
    for (int node = 0; node < static_cast<int>(level.nodes.size()); ++node)
        for (const Pin& pin : PinsOf(level, node))
            if (takes(pin))
                m_wire->takers.push_back(pin);
}

auto Hands::WishIfDropped(const std::optional<Pin>& on) const -> std::optional<Wish>
{
    return m_wire ? WishFor(m_graph, *m_wire, on) : std::nullopt;
}

auto Hands::Typing() const -> std::optional<NumberBox>
{
    if (!m_typed)
        return std::nullopt;

    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    if (level.level != m_typed->node.level)
        return std::nullopt;

    const PlacedNode& node = level.nodes[static_cast<std::size_t>(m_typed->node.node)];
    if (!CanSlide(node))
        return std::nullopt;

    const Rect groove = GrooveOf(m_graph, *m_typed);
    const float front = m_graph.levels[static_cast<std::size_t>(level.level)]
                            .nodes[static_cast<std::size_t>(node.node)]
                            .half.z;
    const Pointer left = InWindow(PointAt(node.body, {groove.left, groove.bottom, front}));
    const Pointer right = InWindow(PointAt(node.body, {groove.right, groove.top, front}));
    return NumberBox{NameOf(m_graph, *m_typed), {left.x, left.y, right.x, right.y}};
}

void Hands::StopTyping()
{
    m_typed.reset();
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

void Hands::PoseWire(int node, int row, Pointer to)
{
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    const SeenLevel seen = SeeLevel(m_graph, level, m_view);
    for (const Pin& pin : PinsOf(seen.level, node))
    {
        if (pin.row != row)
            continue;

        PressLeft(InPoints(level, PlaceOf(seen, pin)), 1);
        Move(to);
        return;
    }
}

/// At once, for leaving the level they're turned on.
void Hands::FaceFront()
{
    PutBack();
    m_turned = m_turnGoal = 0.0f;
    HoldNodes();
}

/// In even steps, and once there, counting from the front again: four quarters are none.
void Hands::StepTurn(float seconds)
{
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

void Hands::Open(int level)
{
    FaceFront();
    m_view.Fly(LookAtLevel(m_graph, m_view, level));
}

void Hands::Pick(const std::optional<NodeName>& name)
{
    if (name == PickedName())
        return;

    m_picked = name ? FindNode(m_graph, *name) : Picked{};
    m_pickedWire.reset();
}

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

auto Hands::PickedName() const -> std::optional<NodeName>
{
    return m_picked.node >= 0 ? std::optional(NameOf(m_graph, m_picked)) : std::nullopt;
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

auto Hands::TakeGroundClick() -> std::optional<GroundPlace>
{
    return std::exchange(m_groundClicked, std::nullopt);
}

auto Hands::GroundAt(Pointer at) const -> GroundPlace
{
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    return GroundUnder(m_graph, LevelInHand(placed), SightAt(at));
}

auto Hands::NodeAt(Pointer at) const -> std::optional<NodeName>
{
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    const Hit hit = NodeUnder(m_graph, level, SightAt(at));
    if (hit.node < 0)
        return std::nullopt;

    return NameOf(m_graph, Picked{level.level, hit.node});
}

auto Hands::BoxOf(const NodeName& name) const -> std::optional<Rect>
{
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    const Picked picked = FindNode(m_graph, name);
    if (picked.node < 0 || picked.level != level.level)
        return std::nullopt;

    return BoxInWindow(OutlineOf(SeeLevel(m_graph, level, m_view), picked.node));
}

auto Hands::BoxInWindow(const Rect& onLevel) const -> Rect
{
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    const Pointer from = InPoints(level, {onLevel.left, onLevel.bottom, 0.0f});
    const Pointer to = InPoints(level, {onLevel.right, onLevel.top, 0.0f});
    return {from.x, from.y, to.x, to.y};
}

auto Hands::NodeCarried() const -> std::optional<CarriedNode>
{
    const bool isCarried = m_holding == Holding::Node && m_node && m_node->at;
    if (!isCarried)
        return std::nullopt;

    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    if (level.level != m_node->node.level)
        return std::nullopt;

    return CarriedNode{NameOf(m_graph, m_node->node),
                       OutlineOf(SeeLevel(m_graph, level, m_view), m_node->node.node)};
}

auto Hands::WiresThrough(const Rect& onLevel) -> std::vector<WireSeen>
{
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const SeenLevel seen = SeeLevel(m_graph, LevelInHand(placed), m_view);
    RouteLevel(seen, m_routes);

    std::vector<WireSeen> found;
    for (const int place : graphview::WiresThrough(m_routes, onLevel))
    {
        const Wire& wire = seen.level.wires[static_cast<std::size_t>(place)];
        const Pin into{wire.to, wire.toRow, true};
        found.push_back({place, NameOf(m_graph, seen.placed.level, into)});
    }
    return found;
}

auto Hands::IsWired(const PinName& pin) const -> bool
{
    const std::optional<PinOnLevel> found = PinNamed(m_graph, pin);
    if (!found)
        return false;

    return HasWire(m_graph.levels[static_cast<std::size_t>(found->level)], found->pin, -1);
}

void Hands::Light(const WireSeen& wire, const std::vector<PinName>& pins, Vec3 colour)
{
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    LitWire lit{.level = LevelInHand(placed).level, .wire = wire.place, .colour = colour};

    for (const PinName& name : pins)
    {
        const std::optional<PinOnLevel> found = PinNamed(m_graph, name);
        if (found)
            lit.pins.push_back(found->pin);
    }
    m_lit.push_back(std::move(lit));
}

void Hands::ShowAll()
{
    m_view.Fly(LookAtLevel(m_graph, m_view, LevelHere()));
}

void Hands::GoUp()
{
    if (m_holding == Holding::Wire || m_holding == Holding::Slider)
    {
        PutBack();
        return;
    }
    if (SideShown() != Side::Front)
    {
        // The shorter way round.
        const float quarters = std::fmod(m_turnGoal, 4.0f);
        const bool isPastTheBack = std::abs(quarters) > 2.0f;
        TurnTo(m_turnGoal - quarters + (isPastTheBack ? std::copysign(4.0f, quarters) : 0.0f));
        return;
    }

    const int parent = m_graph.levels[static_cast<std::size_t>(LevelHere())].parent;
    Open(std::max(parent, 0));
}

/// On what's drawn over the graph to be clicked.
auto Hands::IsOnSigns(Pointer at) const -> bool
{
    const std::vector<TrailStep> trail = TrailTo(m_graph, LevelHere(), m_height);
    return Contains(TurnButton(m_width), at) ||
           std::ranges::any_of(trail,
                               [&](const TrailStep& step) { return Contains(step.box, at); });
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
    m_hasDragged = false;
    m_typed.reset();
    m_click.reset();

    if (Contains(TurnButton(m_width), at))
    {
        TurnAll(1);
        return;
    }
    if (ClickTrail(at))
        return;

    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    // From afar the node's own output is within reach of the collapse mark: right on the mark,
    // the press is the mark's.
    const std::optional<Wish> click = ClickAt(level, at);
    const bool isOnMark = click && std::holds_alternative<CollapseWish>(*click);
    if (!isOnMark && TakePin(level, at))
        return;

    const Hit hit = NodeUnder(m_graph, level, SightAt(at));
    if (hit.node < 0)
    {
        m_held = {};
        m_holding = Holding::Canvas; // what's picked stays until it's let go: this can be a pan
        return;
    }

    m_held = m_picked = {level.level, hit.node};
    m_pickedWire.reset();
    TakeNode(level, hit, clicks);
}

/// Pressed on or near a pin: takes a wire from it.
auto Hands::TakePin(const PlacedLevel& level, Pointer at) -> bool
{
    const std::optional<Pin> pin = PinUnder(level, at);
    if (!pin)
        return false;

    m_wire = TakeWire(m_graph.levels[static_cast<std::size_t>(level.level)], level.level, *pin);
    m_holding = Holding::Wire;
    DragWire(at);
    return true;
}

/// The nearest pin within reach, on a side that's in view. A press on its name tag counts too.
auto Hands::PinUnder(const PlacedLevel& level, Pointer at) const -> std::optional<Pin>
{
    const SeenLevel seen = SeeLevel(m_graph, level, m_view);
    const Vec3 onPlane = OnPlane(RayIn(Undone(level.frame), SightAt(at)), kWirePlane);
    std::optional<Pin> under;
    float nearest = kPinReach;
    for (const PlacedNode& node : level.nodes)
    {
        if (!HasPinsToSee(seen, node))
            continue;

        for (const Tag& tag : TagsOf(seen, node.node))
        {
            if (Contains(tag.box, {onPlane.x, onPlane.y}))
                return tag.pin;
        }
        for (const Pin& pin : PinsOf(seen.level, node.node))
        {
            const Pointer middle = InPoints(level, PlaceOf(seen, pin));
            const float off = std::hypot(at.x - middle.x, at.y - middle.y);
            const bool isCloser = off <= nearest && CanWire(node, pin.isInput);
            if (!isCloser || IsBehindNode(seen, pin, at))
                continue;

            nearest = off;
            under = pin;
        }
    }
    return under;
}

/// Whether a node is big enough on the screen for its pins to be drawn.
auto Hands::HasPinsToSee(const SeenLevel& seen, const PlacedNode& placed) const -> bool
{
    const float pixelsHigh = m_height / m_pixel;
    const float pixelsPerUnit = ScaleOf(placed.body) / m_view.HeightSeen() * pixelsHigh;
    return !IsTiny(seen.level.nodes[static_cast<std::size_t>(placed.node)], pixelsPerUnit);
}

/// Whether another node lies over the pin where the pointer is.
auto Hands::IsBehindNode(const SeenLevel& seen, const Pin& pin, Pointer at) const -> bool
{
    const Hit hit = NodeUnder(m_graph, seen.placed, SightAt(at));
    if (hit.node < 0 || hit.node == pin.node)
        return false;

    const Node& over = seen.level.nodes[static_cast<std::size_t>(hit.node)];
    return PointAt(BodyOnLevel(over), hit.onFace).z > PlaceOf(seen, pin).z;
}

auto Hands::InPoints(const PlacedLevel& level, Vec3 onLevel) const -> Pointer
{
    return InWindow(PointAt(level.frame, onLevel));
}

auto Hands::InWindow(Vec3 world) const -> Pointer
{
    const Vec3 place = m_view.InWindow(world);
    return {(place.x + 1.0f) * 0.5f * m_width, (place.y + 1.0f) * 0.5f * m_height};
}

/// Pressed on a node: gets ready to slide the slider there, opens a group, or gets ready to drag.
void Hands::TakeNode(const PlacedLevel& level, const Hit& hit, int clicks)
{
    const Node& node = Held();
    m_slider = TakeSliderAt(level, hit);
    if (m_slider)
    {
        m_holding = Holding::Slider;
        return;
    }

    m_click = ClickAt(level, m_pointer);

    if (clicks == 2 && node.IsGroup() && !m_click)
    {
        Open(node.inside);
        return;
    }

    m_node = graphview::TakeNode(m_graph, m_held, PointAt(BodyOnLevel(node), hit.onFace));
    m_holding = m_node ? Holding::Node : Holding::Canvas;
}

auto Hands::TakeSliderAt(const PlacedLevel& level, const Hit& hit) const
    -> std::optional<SliderInHand>
{
    const PlacedNode& placed = level.nodes[static_cast<std::size_t>(hit.node)];
    const Level& shown = m_graph.levels[static_cast<std::size_t>(level.level)];
    const Node& node = shown.nodes[static_cast<std::size_t>(hit.node)];
    if (!CanSlide(placed) || !hit.IsOnFront(node))
        return std::nullopt;

    return TakeSlider(m_graph, {level.level, hit.node}, hit.onFace);
}

auto Hands::FrontAt(const PlacedLevel& level, Pointer at) const -> std::optional<FrontHit>
{
    const Hit hit = NodeUnder(m_graph, level, SightAt(at));
    if (hit.node < 0)
        return std::nullopt;

    const PlacedNode& placed = level.nodes[static_cast<std::size_t>(hit.node)];
    const Level& shown = m_graph.levels[static_cast<std::size_t>(level.level)];
    const Node& node = shown.nodes[static_cast<std::size_t>(hit.node)];
    const bool isReadable = CanSlide(placed) && hit.IsOnFront(node) &&
                            HasPinsToSee(SeeLevel(m_graph, level, m_view), placed);
    if (!isReadable)
        return std::nullopt;

    return FrontHit{hit, &node};
}

auto Hands::HeadingAt(const PlacedLevel& level, Pointer at) const -> std::optional<FoldWish>
{
    const std::optional<FrontHit> front = FrontAt(level, at);
    const int row = front ? HeadingUnder(*front->node, front->hit.onFace) : -1;
    if (row < 0)
        return std::nullopt;

    return FoldWish{NameOf(m_graph, Picked{level.level, front->hit.node}),
                    front->node->rows[static_cast<std::size_t>(row)].id};
}

auto Hands::ClickAt(const PlacedLevel& level, Pointer at) const -> std::optional<Wish>
{
    const std::optional<FrontHit> front = FrontAt(level, at);
    if (!front)
        return std::nullopt;

    const Rect mark = CollapseMarkBox(*front->node);
    const Vec3 point = front->hit.onFace;
    const bool isOnMark = HasCollapseMark(*front->node) && point.x >= mark.left &&
                          point.x <= mark.right && point.y >= mark.bottom && point.y <= mark.top;
    if (isOnMark)
        return CollapseWish{NameOf(m_graph, Picked{level.level, front->hit.node})};
    const std::optional<FoldWish> heading = HeadingAt(level, at);
    if (!heading)
        return std::nullopt;

    return *heading;
}

auto Hands::HeadingUnderWire() const -> std::optional<FoldWish>
{
    if (!m_wire || m_wire->over)
        return std::nullopt;

    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    std::optional<FoldWish> heading = HeadingAt(level, m_pointer);
    if (!heading)
        return std::nullopt;

    const Picked node = FindNode(m_graph, heading->node);
    const Node& on = m_graph.levels[static_cast<std::size_t>(node.level)]
                         .nodes[static_cast<std::size_t>(node.node)];
    const auto row = std::ranges::find(on.rows, heading->row, &Row::id);
    if (row == on.rows.end() || row->isOn)
        return std::nullopt;

    heading->onlyOpens = true;
    return heading;
}

void Hands::PressRight(Pointer at)
{
    PutBack(); // what the left button still holds
    m_pointer = m_pressedAt = at;
    m_hasDragged = false;
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    const Hit hit = NodeUnder(m_graph, level, SightAt(at));
    const bool isGround = hit.node < 0 && !IsOnSigns(at);

    m_held = {level.level, hit.node};
    m_holding = hit.node >= 0 ? Holding::NodeTurn : Holding::ViewTurn;
    if (isGround)
        m_groundPressed = GroundUnder(m_graph, level, SightAt(at));
}

void Hands::SlideHeld(Pointer at)
{
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    if (level.level != m_held.level)
        return;

    const Node& node = Held();
    const Mat4& body = level.nodes[static_cast<std::size_t>(m_held.node)].body;
    const Vec3 onFace = OnPlane(RayIn(Undone(body), SightAt(at)), node.half.z);
    m_wishes.push_back(
        SlideWish{NameOf(m_graph, *m_slider), ShareAt(m_graph, *m_slider, onFace.x)});
}

void Hands::DragNode(Pointer to)
{
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    if (level.level != m_node->node.level)
        return;

    const Vec3 onLevel = OnPlane(RayIn(Undone(level.frame), SightAt(to)), m_node->height);
    m_node->at = onLevel - m_node->grabbedAt;
    PutInHand(m_graph, *m_node);
    HoldNodes(); // it's lifted from now on, so wires stay put under it
}

void Hands::DragWire(Pointer to)
{
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    if (level.level != m_wire->level)
    {
        PutBack(); // zoomed out of the level it's on
        return;
    }

    m_wire->loose = OnPlane(RayIn(Undone(level.frame), SightAt(to)), kWirePlane);
    m_wire->over = PinUnder(level, to);
}

void Hands::Move(Pointer to)
{
    const float across = to.x - m_pointer.x;
    const float up = to.y - m_pointer.y;
    m_pointer = to;
    m_hasDragged = m_hasDragged || std::hypot(to.x - m_pressedAt.x, to.y - m_pressedAt.y) > kSlip;

    if (m_holding == Holding::Canvas)
        m_view.Pan(across / m_height, up / m_height);
    else if (m_holding == Holding::Slider && m_hasDragged)
        SlideHeld(to); // also when the hand is still: an undo doesn't take it from there
    else if (m_holding == Holding::Node && m_hasDragged)
        DragNode(to);
    else if (m_holding == Holding::Wire)
        DragWire(to);
}

void Hands::LetGo()
{
    if (m_holding == Holding::Wire)
        DragWire(m_pointer);

    std::optional<Wish> wish;
    if (m_wire) // zoomed out: there's none
        wish = WishIfDropped(m_wire->over);
    if (m_node)
        wish = WishFor(m_graph, *m_node);
    if (wish)
        m_wishes.push_back(*wish);
    if (const std::optional<FoldWish> heading = HeadingUnderWire())
        m_wishes.push_back(*heading);
    if (m_click && !m_hasDragged)
        m_wishes.push_back(*m_click);

    if (m_holding == Holding::Slider && !m_hasDragged)
        m_typed = m_slider;

    const bool isClickOnNothing = m_holding == Holding::Canvas && m_held.node < 0 && !m_hasDragged;
    if (isClickOnNothing)
        PickWireAt(m_pointer);
    if (m_holding == Holding::ViewTurn && !m_hasDragged)
        m_groundClicked = std::move(m_groundPressed);

    PutBack();
}

/// Or nothing, if there's none.
void Hands::PickWireAt(Pointer at)
{
    const std::optional<WireSeen> wire = WireUnder(at);
    m_picked = {};
    m_pickedWire = wire ? std::optional(wire->into) : std::nullopt;
}

void Hands::PutBack()
{
    if (m_holding == Holding::Slider && m_hasDragged)
        m_wishes.push_back(EndDrag{});

    PutNodeHome();
    m_holding = Holding::Nothing;
    m_groundPressed.reset();
    m_click.reset();
    m_slider.reset();
    m_wire.reset();
}

/// It stays there until the show has it moved, if that was asked for.
void Hands::PutNodeHome()
{
    if (!m_node)
        return;

    const int here = LevelHere(); // it can be inside the node, having zoomed in
    const Mat4 was = SettledFrame(m_graph, here);
    PutHome(m_graph, *m_node);
    m_node.reset();
    FollowLevel(was, SettledFrame(m_graph, here));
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

/// Turned by `turn` with all the others, and by the hand if that's holding it.
void Hands::HoldNode(Node& node, float turn, bool isHeld) const
{
    const bool isTurned = isHeld && m_holding == Holding::NodeTurn;
    const float byHand = (m_pointer.x - m_pressedAt.x) * kRadiansPerPoint;
    const float tip = (m_pressedAt.y - m_pointer.y) * kRadiansPerPoint;

    node.lift = isHeld && m_node && m_node->at ? 1.0f : 0.0f;
    node.turn = turn + (isTurned ? byHand : 0.0f);
    node.tip = isTurned ? std::clamp(tip, -kMostTip, kMostTip) : 0.0f;
}

void Hands::HoldNodes()
{
    for (std::size_t level = 0; level < m_graph.levels.size(); ++level)
    {
        const bool isTurned = static_cast<int>(level) == m_turnedLevel;
        const float turn = isTurned ? m_turned * kQuarterTurn : 0.0f;
        std::vector<Node>& nodes = m_graph.levels[level].nodes;
        for (std::size_t i = 0; i < nodes.size(); ++i)
        {
            const Picked here{static_cast<int>(level), static_cast<int>(i)};
            HoldNode(nodes[i], turn, m_holding != Holding::Nothing && here == m_held);
        }
    }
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

    StepTurn(seconds);
    HoldNodes();
    m_view.Step(seconds, DepthInHand(PlaceNodes(m_graph, m_view)));

    // Going in or out of a group brings the fronts back.
    if (m_turned != 0.0f && LevelHere() != m_turnedLevel)
        FaceFront();
    if (m_holding == Holding::Wire)
        DragWire(m_pointer); // what's under the hand may have moved
}

} // namespace gv::graphview
