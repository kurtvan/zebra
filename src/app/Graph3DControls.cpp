// Draws the nodes' own controls over the 3D graph. See Graph3DControls.hpp.

#include "app/Graph3DControls.hpp"

#include "app/BlockRows.hpp"
#include "app/Graph3DBar.hpp"
#include "app/Graph3DBarPlace.hpp"
#include "app/Graph3DSelection.hpp"
#include "app/PaperLook.hpp"
#include "app/nodes/ColourPicker.hpp"
#include "app/nodes/ColourRow.hpp"

#include <imgui_canvas.h>

#include <algorithm>
#include <utility>

namespace gv::app {

namespace {

auto HasControls(const graphview::Node& node) -> bool
{
    return std::ranges::any_of(node.rows,
                               [](const graphview::Row& row) { return row.controlHeight > 0.f; });
}

/// The row that's drawn under the node while that's small. -1: none.
auto RowInReach(const graphview::Node& node) -> int
{
    const auto found = std::ranges::find_if(node.rows, &graphview::Row::staysInReach);
    return found != node.rows.end() ? static_cast<int>(found - node.rows.begin()) : -1;
}

/// Whether a node is too small from here to press its buttons with ease.
auto NeedsReach(const graphview::Front& front, const graphview::Node& node) -> bool
{
    constexpr float kEasyScale = 0.6f; // a button is 13 points high
    const bool isSmall = front.isStraight && front.scale < kEasyScale;
    return isSmall && !node.hidesSliders && RowInReach(node) >= 0;
}

} // namespace

/// A node of the show, and what its controls are drawn with.
struct Graph3DControls::Shown {
    const model::Node& node;
    const std::vector<Control> controls;
    NodeContext& context;
};

/// What there is to see in this frame.
struct Graph3DControls::Shot {
    graphview::Graph& graph;
    int level{0};
    const std::vector<graphview::Picked>& picked;
    const std::vector<graphview::Front>& fronts;
    const Graph3DArea& pane;
    bool isFlying{false};
    std::optional<graphview::Rect> around{};  //!< All that's selected: the bar goes beside it.
    std::vector<graphview::PickedAct> acts{}; //!< For the bar's buttons.

    auto NodeOf(const graphview::Front& front) const -> graphview::Node&
    {
        graphview::Level& on = graph.levels[static_cast<size_t>(level)];
        return on.nodes[static_cast<size_t>(front.node)];
    }
    auto IsInPane(const graphview::Front& front) const -> bool
    {
        return Overlap(front.box, {0.f, 0.f, pane.size.x, pane.size.y});
    }
    auto HasControlsOn(const graphview::Front& front) const -> bool
    {
        return front.isClear && !isFlying && HasControls(NodeOf(front));
    }
    auto HasPanelFor(const graphview::Front& front) const -> bool
    {
        const graphview::Node& node = NodeOf(front);
        return IsInPane(front) && !node.isCollapsed && !node.panel.empty();
    }
    auto IsPicked(const graphview::Front& front) const -> bool
    {
        return std::ranges::find(picked, graphview::Picked{level, front.node}) != picked.end();
    }
    auto IsOnlyPicked(const graphview::Front& front) const -> bool
    {
        return picked.size() == 1 && IsPicked(front);
    }
    /// Only one that's selected alone has its control in the bar, while it's too small to press its
    /// own buttons.
    auto IsInBar(const graphview::Front& front) const -> bool
    {
        const bool isOpen = !NodeOf(front).isCollapsed; // the 2D graph has none either
        return around && IsOnlyPicked(front) && isOpen && !isFlying && IsInPane(front) &&
               NeedsReach(front, NodeOf(front));
    }
};

struct Graph3DControls::Drawing : Shot {
    BlockContext& context;
    SceneNodes& nodes;
};

namespace {

constexpr float kMargin = 8.f; // from what opens beside a block to the pane's edges

/// `box`, which is from the pane's bottom left, on the screen: its top left and bottom right.
auto OnScreen(const graphview::Rect& box, const Graph3DArea& pane) -> std::pair<ImVec2, ImVec2>
{
    const float bottom = pane.origin.y + pane.size.y;
    return {ImVec2(pane.origin.x + box.left, bottom - box.top),
            ImVec2(pane.origin.x + box.right, bottom - box.bottom)};
}

/// So the ids of two nodes' controls differ, also with one id in two groups.
void PushNodeId(const graphview::NodeName& name)
{
    std::string id;
    for (const std::string& group : name.path)
        id += group + "/";
    ImGui::PushID((id + name.node).c_str());
}

/// The input whose row has this id, of a node that chooses one by a click on its row.
void DrawInputChoice(const model::Node& node, const std::string& row, NodeContext& context)
{
    for (const InputSpec& spec : NodeInputs(node, context))
    {
        if (!spec.choice || InputPinId(spec.input, spec.texture) != row)
            continue;

        const RowClick click = context.InputRow(node, spec);
        context.Explain(
            {.name = spec.label, .what = model::InputHelp(node, spec.input), .now = spec.clickNow});

        const auto& onClick = Ui(node.type).inputClicked;
        if (click != RowClick::None && onClick != nullptr)
            onClick(node, spec.input, click, context);
        return;
    }
}

/// The one of the node's `controls` whose row, or panel, has this id.
void DrawControlOf(const model::Node& node,
                   const std::vector<Control>& controls,
                   const std::string& row,
                   NodeContext& context)
{
    const auto found = std::ranges::find_if(controls, [&](const Control& control) {
        const bool isShown = control.visible == nullptr || control.visible(node);
        const bool isRow =
            control.kind != Control::Kind::Inputs && control.kind != Control::Kind::Fold;
        return isShown && isRow && RowIdOf(node, control) == row;
    });

    if (found == controls.end())
        return DrawInputChoice(node, row, context);
    if (found->kind == Control::Kind::Colour) // the graph has its name
        return nodes::DrawColourSwatch(node, *found->colour, context.width, context);

    DrawNodeControl(node, controls, static_cast<int>(found - controls.begin()), context);
}

/// Where a panel `wide` across goes: right of its block, or left of it, or over it, where there's
/// room in the pane. Its top is the block's, if that leaves room for how `tall` it is.
auto PlaceBeside(const std::pair<ImVec2, ImVec2>& block,
                 const Graph3DArea& pane,
                 float wide,
                 float tall) -> ImVec2
{
    constexpr float kBetween = 12.f;
    const float right = pane.origin.x + pane.size.x - kMargin;
    const float highest = pane.origin.y + kMargin;
    const float lowest = std::max(pane.origin.y + pane.size.y - kMargin - tall, highest);
    const float top = std::clamp(block.first.y, highest, lowest);

    if (block.second.x + kBetween + wide <= right)
        return {block.second.x + kBetween, top};
    if (block.first.x - kBetween - wide >= pane.origin.x + kMargin)
        return {block.first.x - kBetween - wide, top};
    return {right - wide, top};
}

/// Draws a control on solid black, so it can be read on any picture, and the picture shows beside
/// it. The black is drawn first, so it's as wide as the control was in the last frame.
void DrawOnBlack(ImVec2 min, ImVec2 max, const std::function<void()>& drawControl)
{
    constexpr float kRoom = 3.f;
    ImGuiStorage& widths = *ImGui::GetStateStorage();
    const ImGuiID id = ImGui::GetID("wide");
    const float right = min.x + widths.GetFloat(id, max.x - min.x) + kRoom;
    ImGui::GetWindowDrawList()->AddRectFilled(min, {std::min(right, max.x), max.y},
                                              ImGui::GetColorU32(ImGuiCol_FrameBg));

    ImGui::SetCursorScreenPos(min);
    ImGui::BeginGroup();
    drawControl();
    ImGui::EndGroup();

    widths.SetFloat(id, ImGui::GetItemRectMax().x - min.x);
}

} // namespace

auto Graph3DControls::NodeAt(ImVec2 point) const -> std::optional<graphview::NodeName>
{
    const auto found = std::ranges::find_if(m_places, [&](const Place& place) {
        return point.x >= place.min.x && point.x < place.max.x && point.y >= place.min.y &&
               point.y < place.max.y;
    });
    return found != m_places.end() ? std::optional(found->node) : std::nullopt;
}

auto Graph3DControls::IsOnBar(ImVec2 point) const -> bool
{
    const ImVec2 off{point.x - m_barAt.x, point.y - m_barAt.y};
    return m_hasBar && off.x >= 0.f && off.x < m_barSize.x && off.y >= 0.f && off.y < m_barSize.y;
}

void Graph3DControls::DrawRow(BlockContext& context,
                              const Shown& shown,
                              graphview::Node& node,
                              int row)
{
    constexpr float kEdge = 1.5f; // outlines lie half outside
    const graphview::Rect box = ControlBoxOf(node, row);
    graphview::Row& on = node.rows[static_cast<size_t>(row)];
    const ImVec2 min(box.left + node.half.x, node.half.y - box.top);
    const ImVec2 max(box.right + node.half.x, node.half.y - box.bottom);

    ImGui::PushID(on.id.c_str());
    ImGui::PushClipRect({min.x - kEdge, min.y - kEdge}, {max.x + kEdge, max.y + kEdge}, true);
    context.width = shown.context.width = max.x - min.x;
    DrawOnBlack(min, max, [&] { DrawControlOf(shown.node, shown.controls, on.id, shown.context); });
    ImGui::PopClipRect();
    ImGui::PopID();

    m_isUsed = m_isUsed || ImGui::IsItemActive();
    on.isControlDrawn = true;
    m_places.push_back(
        {context.node, context.canvas->FromLocal(min), context.canvas->FromLocal(max)});
}

void Graph3DControls::DrawOnFront(Drawing& drawing, const graphview::Front& front)
{
    graphview::Node& node = drawing.NodeOf(front);
    const Graph3DArea& pane = drawing.pane;
    const auto [min, max] = OnScreen(front.box, pane);
    const graphview::Picked place{drawing.level, front.node};
    const PaperLook look(true); // the block is black
    BlockContext& context = drawing.context;
    context.node = NameOf(drawing.graph, place);

    const auto draw = [&](const model::Node& shown, NodeContext& its) {
        ImGuiEx::Canvas canvas;
        canvas.SetView(ImVec2(0.f, 0.f), front.scale);
        ImGui::SetCursorScreenPos(min);
        if (!canvas.Begin("front", ImVec2(max.x - min.x, max.y - min.y)))
            return;

        context.canvas = &canvas;
        context.block = {min.x, min.y, max.x, max.y};
        const Shown with{shown, NodeControls(shown, its), its};
        for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
        {
            const bool isCovered = IsUnderSigns(drawing.graph, drawing.level, pane.size.x,
                                                pane.size.y, ControlBoxIn(front, node, row));
            const bool hasControl = node.rows[static_cast<size_t>(row)].controlHeight > 0.f;
            if (hasControl && !isCovered)
                DrawRow(context, with, node, row);
        }
        context.canvas = nullptr;
        canvas.End();
    };

    PushNodeId(context.node);
    drawing.nodes.With(context.node, draw);
    ImGui::PopID();
}

auto Graph3DControls::DrawBar(const Shot& shot, const std::function<void()>& drawRow)
    -> graphview::Rect
{
    constexpr ImVec2 kPadding{6.f, 6.f};
    const BarSurroundings among{shot.graph,   shot.level,       shot.fronts,
                                *shot.around, shot.pane.size.x, shot.pane.size.y};
    const graphview::Rect box = PlaceBar(among, m_barSize.x, m_barSize.y);

    m_barAt = OnScreen(box, shot.pane).first;
    m_hasBar = true;

    const PaperLook look;
    ImGui::SetCursorScreenPos(m_barAt);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, kPadding);
    ImGui::BeginChild("selection-bar", {0.f, 0.f},
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeX |
                          ImGuiChildFlags_AutoResizeY);
    ImGui::PopStyleVar();

    drawRow();
    const auto pressed = DrawBarButtons(shot.acts);
    if (pressed)
        m_pressed = pressed;

    m_barSize = ImGui::GetWindowSize();
    ImGui::EndChild();
    return box;
}

void Graph3DControls::DrawInReach(Drawing& drawing, const graphview::Front& front)
{
    const graphview::Node& node = drawing.NodeOf(front);
    const int row = RowInReach(node);
    BlockContext& context = drawing.context;
    context.node = NameOf(drawing.graph, graphview::Picked{drawing.level, front.node});
    PushNodeId(context.node);
    ImGui::BeginChild("in-reach", {0.f, 0.f},
                      ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY);

    drawing.nodes.With(context.node, [&](const model::Node& shown, NodeContext& its) {
        const std::string& id = node.rows[static_cast<size_t>(row)].id;
        const graphview::Rect onBlock = ControlBoxOf(node, row);
        context.width = its.width = onBlock.right - onBlock.left;
        DrawControlOf(shown, NodeControls(shown, its), id, its);
    });
    ImGui::EndChild();
    ImGui::PopID();
}

void Graph3DControls::DrawPanel(Drawing& drawing,
                                const graphview::Front& front,
                                const graphview::Rect& beside)
{
    constexpr float kWide = 300.f;
    const Graph3DArea& pane = drawing.pane;
    const std::string& panel = drawing.NodeOf(front).panel;
    const PaperLook look;
    BlockContext& context = drawing.context;
    context.node = NameOf(drawing.graph, graphview::Picked{drawing.level, front.node});

    PushNodeId(context.node);
    ImGui::SetCursorScreenPos(PlaceBeside(OnScreen(beside, pane), pane, kWide, m_panelHeight));
    ImGui::SetNextWindowSizeConstraints({kWide, 0.f}, {kWide, pane.size.y - 2.f * kMargin});
    ImGui::BeginChild(panel.c_str(), {kWide, 0.f},
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);

    m_hasPanel = drawing.nodes.With(context.node, [&](const model::Node& shown, NodeContext& its) {
        if (m_closesPanels)
            its.PresetBrowser(shown).open = false;
        context.width = its.width = ImGui::GetContentRegionAvail().x;
        DrawControlOf(shown, NodeControls(shown, its), panel, its);
    });
    m_panelHeight = ImGui::GetWindowHeight();

    ImGui::EndChild();
    ImGui::PopID();
}

/// What a control opened, over everything. It goes when its node does.
void Graph3DControls::DrawList(BlockContext& context)
{
    if (context.asksFor)
    {
        m_list = context.asksFor;
        ImGui::OpenPopup("block-list");
    }

    const PaperLook look;
    const NodePopup popup("block-list", m_list ? m_list->kind : 0, context);
    if (!popup.IsOpen())
        return m_list.reset();

    const bool isThere =
        m_list &&
        SceneNodes(context).With(m_list->node, [&](const model::Node& shown, NodeContext& its) {
            context.width = its.width = Ui(shown.type).width; // as on the 2D graph
            DrawNodePopup(shown, m_list->kind, its);
        });
    if (!isThere)
        ImGui::CloseCurrentPopup();
}

/// Working out the signals costs something, so not for blocks that are only words from here.
auto Graph3DControls::HasAnythingToDraw(const Shot& shot,
                                        const std::vector<graphview::Front>& fronts) const -> bool
{
    return m_list || std::ranges::any_of(fronts, [&](const graphview::Front& front) {
               return shot.HasControlsOn(front) || shot.HasPanelFor(front) || shot.IsInBar(front);
           });
}

void Graph3DControls::DrawAll(Drawing& drawing, const std::vector<graphview::Front>& fronts)
{
    const Graph3DArea& pane = drawing.pane;
    ImGui::PushClipRect(pane.origin, {pane.origin.x + pane.size.x, pane.origin.y + pane.size.y},
                        true);
    for (const graphview::Front& front : fronts)
    {
        if (drawing.HasControlsOn(front))
            DrawOnFront(drawing, front);
    }

    const auto inBar = std::ranges::find_if(
        fronts, [&](const graphview::Front& front) { return drawing.IsInBar(front); });
    const bool hasRow = inBar != fronts.end();
    const auto drawRow = [&] {
        if (hasRow)
            DrawInReach(drawing, *inBar);
    };
    const bool hasBar = hasRow || !drawing.acts.empty();
    const auto bar = hasBar ? std::optional(DrawBar(drawing, drawRow)) : std::nullopt;

    for (const graphview::Front& front : fronts)
    {
        const bool hasBarBeside = bar && drawing.IsOnlyPicked(front);
        if (drawing.HasPanelFor(front))
            DrawPanel(drawing, front, hasBarBeside ? Around(front.box, *bar) : front.box);
    }
    ImGui::PopClipRect();
    DrawList(drawing.context);
}

/// What the bar goes beside, and its buttons. None while the hand has a box or a wire: it would
/// cover where they go.
void Graph3DControls::PlanBar(Shot& shot, const graphview::Hands& hands, const model::Graph& scene)
{
    const bool isInTheWay = hands.BoxSeen() || hands.WireHeld();
    const std::optional<graphview::PickedWish> picked = hands.PickedHere();
    if (isInTheWay || !picked)
        return;

    shot.around = hands.BoxOfPicked();
    if (!shot.around)
        return;

    const bool isSeen = Overlap(*shot.around, {0.f, 0.f, shot.pane.size.x, shot.pane.size.y});
    if (isSeen && !shot.isFlying)
        shot.acts = WhatFits(*picked, scene);

    for (const graphview::Rect& label : shot.pane.labels)
        shot.around = Around(*shot.around, label);
}

void Graph3DControls::Draw(graphview::Graph& graph,
                           const graphview::View& view,
                           const graphview::Hands& hands,
                           NodeContext& app,
                           const Graph3DArea& pane)
{
    const std::vector<graphview::PlacedLevel> placed = PlaceNodes(graph, view);
    const graphview::PlacedLevel& level = LevelInHand(placed);
    const std::vector<graphview::Front> fronts =
        FrontsOf(graph, level, view, pane.size.x, pane.size.y);
    Shot shot{graph, level.level, hands.PicksSeen().nodes, fronts, pane, view.IsFlying()};
    PlanBar(shot, hands, app.SceneGraph());

    const bool wasUsed = std::exchange(m_isUsed, false);
    m_places.clear();
    m_hasPanel = m_hasBar = false;

    if (HasAnythingToDraw(shot, fronts))
    {
        const model::SignalValues signals = app.Signals();
        BlockContext context(app, signals);
        context.pane = {pane.origin.x, pane.origin.y, pane.origin.x + pane.size.x,
                        pane.origin.y + pane.size.y};
        SceneNodes nodes(context);
        Drawing drawing{shot, context, nodes};
        DrawAll(drawing, fronts);
    }
    else if (!shot.acts.empty())
        DrawBar(shot, [] {});
    m_closesPanels = false;

    // Also when it's gone from under the hand, and can't end its edit itself.
    if (wasUsed && !m_isUsed)
        app.EndEdit();
}

void Graph3DControls::LetGo(NodeContext& app)
{
    if (std::exchange(m_isUsed, false))
        app.EndEdit();

    m_list.reset();
    m_places.clear();
    m_hasBar = false;
    m_pressed.reset(); // it was for what was selected there
}

} // namespace gv::app
