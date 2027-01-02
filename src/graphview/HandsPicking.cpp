// Picking nodes and wires, one by one or with a box, and what's asked for them. See Hands.hpp.

#include "graphview/Hands.hpp"

#include "graphview/Fronts.hpp"

#include <algorithm>

namespace gv::graphview {

// --- By name -------------------------------------------------------------------------------------

void Hands::PickAll(const std::vector<NodeName>& names)
{
    if (names == PickedNames())
        return;

    Picks found;
    for (const NodeName& name : names)
    {
        const Picked node = FindNode(m_graph, name);
        if (node.node >= 0)
            found.nodes.push_back(node);
    }

    const bool areAllGone = found.IsEmpty() && !names.empty();
    if (areAllGone)
        found.wires = m_picks.wires; // whoever has the names may not know yet
    m_picks = std::move(found);
}

void Hands::Pick(const NodeName& name)
{
    PickAll({name});
}

void Hands::PickUnlessPicked(const NodeName& name)
{
    const std::vector<NodeName> names = PickedNames();
    const bool isPicked = std::ranges::find(names, name) != names.end();
    if (!isPicked)
        Pick(name);
}

void Hands::PickAllHere()
{
    if (m_holding != Holding::Nothing)
        return;

    const int here = LevelHere();
    const std::vector<Node>& nodes = m_graph.levels[static_cast<std::size_t>(here)].nodes;
    m_picks = {};
    for (int node = 0; node < static_cast<int>(nodes.size()); ++node)
    {
        if (!IsGroupEdge(nodes[static_cast<std::size_t>(node)]))
            m_picks.nodes.push_back({here, node});
    }
}

auto Hands::PickedNames() const -> std::vector<NodeName>
{
    std::vector<NodeName> names;
    for (const Picked& node : m_picks.nodes)
        names.push_back(NameOf(m_graph, node));
    return names;
}

auto Hands::PickedNode() const -> Picked
{
    return m_picks.nodes.size() == 1 ? m_picks.nodes.front() : Picked{};
}

// --- What's picked, as it's seen -----------------------------------------------------------------

auto Hands::PicksSeen() const -> const Picks&
{
    return m_box && m_hasDragged ? m_box->taken : m_picks;
}

auto Hands::WiresPicked() const -> std::vector<WireSeen>
{
    return WiresHere(PicksSeen().wires);
}

auto Hands::WiresHere(const std::vector<PinName>& names) const -> std::vector<WireSeen>
{
    if (names.empty())
        return {};

    const int here = LevelHere();
    const Level& level = m_graph.levels[static_cast<std::size_t>(here)];
    std::vector<WireSeen> seen;
    for (const PinName& name : names)
    {
        const std::optional<PinOnLevel> into = PinNamed(m_graph, name);
        const bool isHere = into && into->level == here;
        const int wire = isHere ? WireInto(level, into->pin) : -1;
        if (wire >= 0)
            seen.push_back({wire, name});
    }
    return seen;
}

auto Hands::WaysOf(const std::vector<WireSeen>& wires) -> WireWays
{
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    const SeenLevel seen = SeeLevel(m_graph, level, m_view);
    RouteLevel(seen, m_routes);
    const auto inWindow = [&](const Rect& onLevel) {
        const Pointer from = InPoints(level, {onLevel.left, onLevel.bottom, kWirePlane});
        const Pointer to = InPoints(level, {onLevel.right, onLevel.top, kWirePlane});
        return Rect{from.x, from.y, to.x, to.y};
    };

    WireWays found;
    for (const WireSeen& wire : wires)
    {
        const Way& way = m_routes.ways[static_cast<std::size_t>(wire.place)];
        std::vector<Piece>& pieces = found.ways.emplace_back();
        for (std::size_t i = 1; i < way.size(); ++i)
        {
            const Pointer from = InPoints(level, way[i - 1]);
            const Pointer to = InPoints(level, way[i]);
            pieces.push_back({{from.x, from.y, 0.0f}, {to.x, to.y, 0.0f}});
        }
    }

    for (const PlacedNode& placedNode : level.nodes)
    {
        const int node = placedNode.node;
        found.nodes.push_back(inWindow(CoverOf(seen, node)));
        if (ShowsSide(seen, node))
            found.nodes.push_back(inWindow(TitleTagOf(seen, node).box));
    }
    return found;
}

auto Hands::HasPicksHere() const -> bool
{
    const bool hasNodes = !m_picks.nodes.empty() && m_picks.nodes.front().level == LevelHere();
    return hasNodes || !WiresPicked().empty();
}

void Hands::ShowPicked()
{
    const Picked picked = PickedNode();
    if (picked.node < 0)
        return;

    PutBack();
    m_view.Fly(LookAtNode(m_graph, m_view, picked));
}

void Hands::ShowPickedIfHidden()
{
    const Picked picked = PickedNode();
    if (picked.node < 0)
        return;

    const Node& node = m_graph.levels[static_cast<std::size_t>(picked.level)]
                           .nodes[static_cast<std::size_t>(picked.node)];
    const Mat4 body = SettledFrame(m_graph, picked.level) * BodyOnLevel(node);
    const Pointer title = InWindow(PointAt(body, TitleAt(node)));
    const bool isSeen = Contains({0.0f, 0.0f, m_width, m_height}, title);
    if (!isSeen)
        ShowPicked();
}

auto Hands::PartPicked() const -> std::optional<Rect>
{
    if (!HasPicksHere())
        return std::nullopt;

    const Level& level = m_graph.levels[static_cast<std::size_t>(LevelHere())];
    std::optional<Rect> part;
    const auto add = [&](int node) {
        const Rect box = BoundsOf(level.nodes[static_cast<std::size_t>(node)]);
        part = part ? Around(*part, box) : box;
    };

    for (const Picked& picked : m_picks.nodes)
        add(picked.node);
    for (const WireSeen& picked : WiresPicked())
    {
        const Wire& wire = level.wires[static_cast<std::size_t>(picked.place)];
        add(wire.from);
        add(wire.to);
    }
    return part;
}

void Hands::ShowPicks(bool isCloseUp)
{
    const std::optional<Rect> part = PartPicked();
    if (!part)
        return ShowAll();

    const int here = LevelHere();
    Look look = LookAtPart(m_graph, m_view, here, *part);
    if (!isCloseUp)
        look.distance = std::max(look.distance, LookAtLevel(m_graph, m_view, here).distance);
    m_view.Fly(look);
}

void Hands::ShowArranged()
{
    if (!HasSeveralPicked())
        return ShowAll();

    const std::optional<Rect> box = BoxOfPicked();
    const bool isSeen = box && box->left >= 0.0f && box->right <= m_width && box->bottom >= 0.0f &&
                        box->top <= m_height;
    if (!isSeen)
        ShowPicks(false);
}

// --- By clicks -----------------------------------------------------------------------------------

/// A node that isn't picked is at once, for the drag that may follow. The rest waits for the button
/// to go up: a drag of one of several takes them all along, and so it doesn't unpick them.
void Hands::PressNode(const PlacedLevel& level, const Hit& hit, int clicks, bool isAdding)
{
    m_held = {level.level, hit.node};
    m_ifClicked = isAdding ? Toggled(m_graph, m_picks, m_held) : Picks{.nodes = {m_held}};
    if (isAdding)
        return TakeNodes(hit);

    if (!m_picks.Has(m_held))
        m_picks = *m_ifClicked;
    TakeNode(level, hit, clicks);

    const bool isOnControl = m_slider || m_click;
    if (isOnControl)
        m_ifClicked.reset(); // the click is for that: the others stay picked too
}

/// Gets ready to drag the held node, and if it's picked, all that are picked with it.
void Hands::TakeNodes(const Hit& hit)
{
    const bool isPicked = m_picks.Has(m_held);
    const Vec3 onLevel = PointAt(BodyOnLevel(Held()), hit.onFace);
    m_nodes =
        graphview::TakeNodes(m_graph, isPicked ? m_picks.nodes : std::vector{m_held}, onLevel);
    m_holding = m_nodes.empty() ? Holding::Canvas : Holding::Node;
}

/// What the box is round, or what was clicked.
void Hands::PickLetGo()
{
    if (m_box && m_hasDragged)
        PickBoxed();
    else if (m_box && m_box->isForWires && !m_box->isAdding)
        RemoveClickedWire(m_pointer);
    else if (m_box)
        PickWireAt(m_pointer, m_box->isAdding);
    else if (m_ifClicked && !m_hasDragged)
        m_picks = *m_ifClicked;
}

/// A box has no wire to look at most, so it doesn't turn any nodes: the bar's Turn does.
void Hands::PickBoxed()
{
    const bool isMore = m_box->isAdding && !m_picks.wires.empty();
    m_turnsEnds = m_turnsEnds && isMore;
    m_picks = m_box->taken;
}

/// Or nothing, if there's none and it isn't to add one. The nodes at its ends turn to show it.
void Hands::PickWireAt(Pointer at, bool isAdding)
{
    const std::optional<WireSeen> wire = WireUnder(at);
    if (wire && isAdding)
        m_picks = Toggled(std::move(m_picks), wire->into);
    else if (wire)
        m_picks = {.wires = {wire->into}};
    else if (!isAdding)
        m_picks = {};

    if (wire)
        m_turnsEnds = true;
}

auto Hands::WireUnder(Pointer at) -> std::optional<WireSeen>
{
    constexpr float kReach = 10.0f; // points
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    const bool isCovered =
        IsOnSigns(at) || PinUnder(level, at) || NodeUnder(m_graph, level, SightAt(at)).node >= 0;
    if (isCovered)
        return std::nullopt;

    const Vec3 from = OnWires(level, {at.x - kReach, at.y - kReach});
    const Vec3 to = OnWires(level, {at.x + kReach, at.y + kReach});
    const std::vector<WireSeen> found = WiresThrough({from.x, from.y, to.x, to.y});
    return found.empty() ? std::nullopt : std::optional(found.front());
}

// --- For a menu ----------------------------------------------------------------------------------

auto Hands::TakeMenuClick() -> std::optional<MenuClick>
{
    return std::exchange(m_menuClicked, std::nullopt);
}

/// A group's own pins have none: nothing in a menu is for them.
auto Hands::MenuUnder(const PlacedLevel& level, const Hit& hit, Pointer at)
    -> std::optional<MenuClick>
{
    if (IsOnSigns(at))
        return std::nullopt;

    if (hit.node < 0)
    {
        const std::optional<WireSeen> wire = WireUnder(at);
        return wire ? std::optional(MenuClick{.wire = wire->into}) : std::nullopt;
    }

    const Level& shown = m_graph.levels[static_cast<std::size_t>(level.level)];
    if (IsGroupEdge(shown.nodes[static_cast<std::size_t>(hit.node)]))
        return std::nullopt;

    return MenuClick{.node = NameOf(m_graph, Picked{level.level, hit.node})};
}

void Hands::PickForMenu(const MenuClick& click)
{
    if (click.node)
        PickUnlessPicked(*click.node);
    else if (!m_picks.Has(*click.wire))
    {
        m_picks = {.wires = {*click.wire}};
        m_turnsEnds = false; // nothing moves under the menu
    }

    m_menuClicked = click;
}

void Hands::RemoveClickedWire(Pointer at)
{
    const std::optional<WireSeen> wire = WireUnder(at);
    if (!wire)
    {
        m_picks = {}; // a click on nothing, as without Option
        return;
    }

    m_wishes.push_back(PickedWish{.act = PickedAct::Delete, .wires = {wire->into}});
}

// --- With a box ----------------------------------------------------------------------------------

/// What's picked stays until it's let go: this can be a click.
void Hands::StartBox(const PlacedLevel& level, Pointer at, const PressKeys& keys)
{
    const Vec3 corner = OnWires(level, at);
    m_held = {};
    m_holding = Holding::Box;
    m_box = BoxInHand{.level = level.level,
                      .from = corner,
                      .to = corner,
                      .isAdding = keys.isAdding,
                      .isForWires = keys.isForWires};
}

void Hands::DragBox(Pointer to)
{
    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    if (level.level != m_box->level)
        return PutBack(); // zoomed into another

    const SeenLevel seen = SeeLevel(m_graph, level, m_view);
    RouteLevel(seen, m_routes);
    m_box->to = OnWires(level, to);
    m_box->taken = TakenBy(*m_box, m_graph, seen, m_routes, m_picks);
}

auto Hands::BoxSeen() const -> std::optional<Rect>
{
    return m_box && m_hasDragged ? std::optional(BoxInWindow(RectOf(*m_box))) : std::nullopt;
}

// --- What's asked for it -------------------------------------------------------------------------

auto Hands::PickedHere() const -> std::optional<PickedWish>
{
    if (!HasPicksHere())
        return std::nullopt;

    PickedWish picked;
    for (const Picked& node : m_picks.nodes)
        picked.nodes.push_back(NameOf(m_graph, node.level, Pin{node.node}).node);
    for (const WireSeen& wire : WiresPicked())
        picked.wires.push_back(wire.into);
    return picked;
}

auto Hands::BoxOfPicked() const -> std::optional<Rect>
{
    if (!HasPicksHere())
        return std::nullopt;

    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    const SeenLevel seen = SeeLevel(m_graph, level, m_view);
    std::optional<Rect> box;
    const auto add = [&](const Rect& more) { box = box ? Around(*box, more) : more; };

    for (const Picked& node : m_picks.nodes)
        add(BoxInWindow(OutlineOf(seen, node.node)));
    for (const WireSeen& picked : WiresPicked())
    {
        const Wire& wire = seen.level.wires[static_cast<std::size_t>(picked.place)];
        const Pointer from = InPoints(level, PlaceOf(seen, {wire.from, wire.fromRow, false}));
        const Pointer to = InPoints(level, PlaceOf(seen, {wire.to, wire.toRow, true}));
        add(Around({from.x, from.y, from.x, from.y}, {to.x, to.y, to.x, to.y}));
    }
    return box;
}

auto Hands::HasSeveralPicked() const -> bool
{
    if (!HasPicksHere())
        return false;

    const std::vector<Node>& nodes = m_graph.levels[static_cast<std::size_t>(LevelHere())].nodes;
    const auto picked = std::ranges::count_if(m_picks.nodes, [&](const Picked& node) {
        return !IsGroupEdge(nodes[static_cast<std::size_t>(node.node)]);
    });
    return picked > 1;
}

/// A group's own pins aren't nodes of the show, so they're never among them.
void Hands::AskToArrange()
{
    if (m_holding != Holding::Nothing)
        return;

    const int here = LevelHere();
    const bool isForPicked = HasSeveralPicked();
    const std::vector<Node>& nodes = m_graph.levels[static_cast<std::size_t>(here)].nodes;
    PickedWish wish{.act = PickedAct::Arrange};
    for (int node = 0; node < static_cast<int>(nodes.size()); ++node)
    {
        const Picked place{here, node};
        const bool isWanted = !isForPicked || m_picks.Has(place);
        if (isWanted && !IsGroupEdge(nodes[static_cast<std::size_t>(node)]))
            wish.nodes.push_back(NameOf(m_graph, place));
    }
    if (!wish.nodes.empty())
        m_wishes.push_back(std::move(wish));
}

void Hands::AskForPicked(PickedAct act)
{
    if (act == PickedAct::Arrange)
        return AskToArrange();
    if (act == PickedAct::TurnEnds)
        return TurnEnds();

    std::optional<PickedWish> wish = PickedHere();
    if (m_holding != Holding::Nothing || !wish)
        return;

    wish->act = act;
    m_wishes.push_back(std::move(*wish));
}

} // namespace gv::graphview
