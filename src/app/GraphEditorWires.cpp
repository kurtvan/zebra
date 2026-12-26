// The node canvas's wires: routed round the nodes as right-angle polylines (WireRoute.hpp), each with its own
// point on a pin several wires share, drawn under the nodes, hover-tested here, and checked while one is dragged.

#include "app/GraphEditor.hpp"

#include "app/GraphEditorLook.hpp"
#include "app/Widgets.hpp"
#include "app/WireDrop.hpp"
#include "app/WireLook.hpp"

#include <imgui_internal.h>
#include <imgui_node_editor.h>

#include <algorithm>

namespace ed = ax::NodeEditor;

namespace gv::app {

namespace {

constexpr float kWireHitDistance = 6.f; //!< Screen pixels from a wire that hover and click it.
constexpr int kUnderlayChannel = 5;     //!< imgui-node-editor's c_UserChannel_Underlay: over the grid, under nodes.

} // namespace

void GraphEditor::DrawWires(const model::Graph& graph, const NodeContext& context)
{
    std::vector<WireBox> boxes = CollectWireBoxes(graph);
    const std::vector<ShownWire> shown = CollectShownWires(graph, context);
    std::vector<DrawnWire> drawn;
    std::vector<WireEnds> ends = PlaceWireEnds(shown, drawn);
    RouteChangedWires(std::move(boxes), std::move(ends));
    ChooseWireDrop(drawn);
    m_hoveredWire = FindHoveredWire(drawn);
    PaintWires(drawn);
}

auto GraphEditor::CollectWireBoxes(const model::Graph& graph) -> std::vector<WireBox>
{
    std::vector<WireBox> boxes;
    m_wireBox.clear();
    for (const auto& node : graph.nodes)
    {
        const ImVec2 at = ed::GetNodePosition(NodeKey(node.id));
        const ImVec2 extent = ed::GetNodeSize(NodeKey(node.id));
        m_wireBox[node.id] = static_cast<int>(boxes.size());
        boxes.push_back({at, ImVec2(at.x + extent.x, at.y + extent.y)});
    }
    return boxes;
}

auto GraphEditor::CollectShownWires(const model::Graph& graph, const NodeContext& context)
    -> std::vector<ShownWire>
{
    // The editor keeps a link per wire, for selection and delete, but with a negative thickness: it then never
    // draws it or hit-tests its curve. The wires are drawn and hit-tested here, as routed polylines.
    constexpr float kHiddenLink = -1.0e6f;

    // The wires with both pins on the canvas, the picked-up one too, so it keeps its place on its pins.
    std::vector<ShownWire> shown;
    for (const auto& wire : graph.wires)
    {
        const model::Node* from = graph.Find(wire.fromNode);
        const auto kind =
            from != nullptr ? model::OutputKind(*from, wire.fromOutput) : std::nullopt;
        if (!kind)
            continue;

        const uint64_t key = WireKey(wire);
        m_wires[key] = wire;
        const bool moving = m_moving && *m_moving == wire; // picked up: DrawMovingWire draws it at the pointer
        const uint64_t out = OutputKey(wire.fromNode, wire.fromOutput);
        const uint64_t in = InputKey(wire.toNode, model::WireInput(graph, wire), wire.textureName);
        if (!moving)
            ed::Link(key, out, in, kInvisible, kHiddenLink);

        auto a = m_pins.find(out);
        auto b = m_pins.find(in);
        if (a == m_pins.end() || b == m_pins.end())
            continue;

        const ImVec4 color = IntoLostParam(graph, wire) ? kBrokenWire : WireColor(*kind);
        const double share = nodes::ShareThroughWire(wire, context);
        shown.push_back({&wire, key, &a->second, &b->second, color, share});
    }
    return shown;
}

auto GraphEditor::IntoLostParam(const model::Graph& graph, const model::Wire& wire) -> bool
{
    const model::Node* to = wire.param.empty() ? nullptr : graph.Find(wire.toNode);
    const int param = to != nullptr ? model::ParamIndex(*to, wire.param) : -1;
    return param >= 0 && model::ParamsFor(*to)[static_cast<size_t>(param)].lost;
}

auto GraphEditor::PlaceWireEnds(const std::vector<ShownWire>& shown, std::vector<DrawnWire>& drawn) -> std::vector<WireEnds>
{
    // Each wire's ends: at a pin several wires share, its own point on the pill, in the order of the wires'
    // other ends (AttachSlots), so they don't cross at the pin and each keeps its own run out of it.
    std::vector<ImVec2> fromPoint(shown.size());
    std::vector<ImVec2> toPoint(shown.size());
    std::map<const Pin*, std::vector<size_t>> atPin;
    for (size_t i = 0; i < shown.size(); ++i)
    {
        atPin[shown[i].out].push_back(i);
        atPin[shown[i].in].push_back(i);
    }
    for (const auto& [pin, wires] : atPin)
    {
        std::vector<ImVec2> others;
        for (size_t i : wires)
            others.push_back((pin->output ? shown[i].in : shown[i].out)->center);
        const std::vector<int> slots = AttachSlots(others, pin->side);
        const std::vector<ImVec2> points = AttachPoints(pin->center, std::max(pin->wires, static_cast<int>(wires.size())), pin->side);
        for (size_t k = 0; k < wires.size(); ++k)
            (pin->output ? fromPoint : toPoint)[wires[k]] = points[static_cast<size_t>(slots[k])];
    }
    std::vector<WireEnds> ends;
    m_wireFrom.clear();
    for (size_t i = 0; i < shown.size(); ++i)
    {
        m_wireFrom[shown[i].key] = fromPoint[i];
        if (m_moving && *m_moving == *shown[i].wire)
            continue;
        drawn.push_back({shown[i].key, shown[i].color, shown[i].share});
        ends.push_back({fromPoint[i], toPoint[i], WireBoxOf(shown[i].wire->fromNode), WireBoxOf(shown[i].wire->toNode)});
    }
    return ends;
}

void GraphEditor::RouteChangedWires(std::vector<WireBox> boxes, std::vector<WireEnds> ends)
{
    const int carried = CarriedBoxIndex();
    const bool unchanged = boxes == m_wireBoxes && ends == m_wireEnds && carried == m_wireCarried;

    if (unchanged)
        return;

    m_wireLines = RouteUnderCarried(boxes, ends, carried);
    m_wireCarried = carried;
    m_wireBoxes = std::move(boxes);
    m_wireEnds = std::move(ends);
}

auto GraphEditor::FindHoveredWire(const std::vector<DrawnWire>& drawn) const -> uint64_t
{
    // Over bare canvas only: not over a node or pin, nor during a drag or a menu.
    const bool bare = m_hovered && m_nodeUnderMouse.empty() && !m_dragStart && !ImGui::IsMouseDragging(ImGuiMouseButton_Left) &&
                      !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    if (!bare)
        return 0;
    uint64_t hovered = 0;
    float nearest = kWireHitDistance / m_zoom;
    for (size_t i = 0; i < m_wireLines.size(); ++i)
    {
        const float distance = DistanceToPolyline(m_mouseCanvas, m_wireLines[i]);
        if (distance <= nearest)
        {
            nearest = distance;
            hovered = drawn[i].key;
        }
    }
    return hovered;
}

void GraphEditor::PaintWires(const std::vector<DrawnWire>& drawn) const
{
    // Under the nodes, over the grid: the editor's underlay channel. Over a picture, thicker and
    // with a dark edge, to stand out from the visuals. One polyline per wire: its joins are mitred,
    // so thick corners don't notch.
    const float thickness = m_pictureBehind ? 3.f : 2.f;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const int channel = draw->_Splitter._Current;

    draw->ChannelsSetCurrent(kUnderlayChannel);

    for (size_t i = 0; i < m_wireLines.size(); ++i)
        PaintWire(draw, m_wireLines[i], drawn[i], thickness);

    draw->ChannelsSetCurrent(channel);
}

void GraphEditor::PaintWire(ImDrawList* draw,
                            const std::vector<ImVec2>& line,
                            const DrawnWire& wire,
                            float thickness) const
{
    const ImVec2* points = line.data();
    const int count = static_cast<int>(line.size());
    const bool selected = ed::IsLinkSelected(wire.key);
    const bool hovered = wire.key == m_hoveredWire && !selected;
    const bool showing = wire.share > 0.0;
    const bool lit = m_wireDrop && m_wireDrop->key == wire.key;
    const bool edged = m_pictureBehind && !selected && !hovered && !showing && !lit;

    const ImU32 selectedGlow = ImGui::GetColorU32(kAccent);
    const ImU32 hoveredGlow = ImGui::GetColorU32(FadeColor(kAccent, 0.8f));
    const ImU32 darkEdge = ImGui::GetColorU32(CurrentTheme().wireEdge);
    const ImU32 colour = ImGui::GetColorU32(wire.color);

    // What a live switcher shows: a band in the live colour, as wide as its share of the picture.
    if (showing)
    {
        const float band = thickness + 2.f + 5.f * static_cast<float>(wire.share);
        draw->AddPolyline(points, count, ImGui::GetColorU32(CurrentTheme().ok), ImDrawFlags_None,
                          band);
    }

    // Where a node being carried would go if let go now.
    if (lit)
    {
        const ImU32 glow = ImGui::GetColorU32(kGreen);
        draw->AddPolyline(points, count, glow, ImDrawFlags_None, thickness + 6.f);
    }

    if (selected)
        draw->AddPolyline(points, count, selectedGlow, ImDrawFlags_None, thickness + 4.5f);

    if (hovered)
        draw->AddPolyline(points, count, hoveredGlow, ImDrawFlags_None, thickness + 3.5f);

    if (edged)
        draw->AddPolyline(points, count, darkEdge, ImDrawFlags_None, thickness + 2.f);

    draw->AddPolyline(points, count, colour, ImDrawFlags_None, thickness);
}

auto GraphEditor::WireBoxOf(const std::string& node) const -> int
{
    auto it = m_wireBox.find(node);
    return it != m_wireBox.end() ? it->second : -1;
}

auto GraphEditor::Accepts(const model::Graph& graph, const Pin& pin) -> bool
{
    if (!m_dragStart)
        return true;

    const model::Graph& checked = m_dragGraph ? *m_dragGraph : graph; // without a picked-up wire
    const Pin& from = *m_dragStart;
    const uint64_t key = PinKey(pin);
    if (key == PinKey(from))
        return true;
    if (from.output == pin.output)
        return false;
    if (auto it = m_accepts.find(key); it != m_accepts.end())
        return it->second;

    const Pin& out = from.output ? from : pin;
    const Pin& in = from.output ? pin : from;
    const auto errors =
        model::ConnectErrors(checked, out.node, in.node, in.input, in.texture, out.outputIndex);
    m_accepts[key] = errors.empty();
    return errors.empty();
}

} // namespace gv::app
