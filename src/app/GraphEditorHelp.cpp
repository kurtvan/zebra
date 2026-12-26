// Help on the node canvas: what the node, pin, wire or empty canvas under the pointer is for. The words are
// the model's (model/nodes/NodeHelp.hpp); the box is Help.hpp's. A node explains itself before its rows are
// drawn, so a row or a pin under the pointer speaks in its place.

#include "app/CanvasHelp.hpp"
#include "app/GraphEditor.hpp"
#include "app/nodes/NodeUi.hpp"
#include "model/nodes/NodeDef.hpp"

#include <imgui_node_editor.h>

namespace ed = ax::NodeEditor;

namespace gv::app {

namespace {

auto PointerIsOn(ImVec2 min, ImVec2 max) -> bool
{
    constexpr ImGuiHoveredFlags kFlags =
        ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem;
    return ImGui::IsWindowHovered(kFlags) && ImGui::IsMouseHoveringRect(min, max, false);
}

/// "a picture": what a wire of this kind carries.
auto Carried(model::PortKind kind) -> const char*
{
    switch (kind)
    {
        case model::PortKind::Picture:
            return "a picture";
        case model::PortKind::Number:
            return "a number";
        case model::PortKind::Audio:
            return "sound";
        case model::PortKind::Scene3D:
            return "3D objects";
        case model::PortKind::Field:
            return "a field, a number at every point,";
    }
    return "something";
}

/// The help for the pin of `node`'s setting `param`.
auto SettingPinHelp(const model::ParamDef& param) -> HelpText
{
    const bool isSlider = param.kind == model::ParamKind::Slider && !param.passThrough;
    const bool saysWhatToWire = param.lost || !isSlider;

    return {.name = param.label,
            .what = param.tooltip != nullptr ? param.tooltip : "",
            .next = saysWhatToWire ? "" : "Wire a number in here to move it."};
}

auto InputPinHelp(const model::Node& node, const InputSpec& spec) -> HelpText
{
    const int param = spec.input - model::ParamInput(node, 0);
    const auto params = model::ParamsFor(node);

    if (param >= 0 && param < static_cast<int>(params.size()))
        return SettingPinHelp(params[static_cast<size_t>(param)]);

    return {.name = spec.label, .what = model::InputHelp(node, spec.input)};
}

} // namespace

void GraphEditor::ExplainCanvas(const CanvasArea& area)
{
    const bool hovered = HelpIsShowing() && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
    if (!hovered)
        return;

    ExplainArea({.name = "Graph",
                 .what =
                     "Each box is a node: it makes something, or changes it. Wires carry it from "
                     "left to right, and what reaches the Viewport is the picture.",
                 .next = "Right-click to add a node. Drag from one dot to another to wire them."},
                area.origin, area.corner);
}

void GraphEditor::ExplainNode(const model::Node& node, NodeContext& context)
{
    const uint64_t key = NodeKey(node.id);
    const ImVec2 min = ed::GetNodePosition(key);
    const ImVec2 size = ed::GetNodeSize(key);
    const ImVec2 max(min.x + size.x, min.y + size.y);

    if (!HelpIsShowing() || !PointerIsOn(min, max))
        return;

    const std::string title = NodeTitle(node, context);
    const model::NodeHelp help = model::HelpFor(node);
    ExplainCanvasArea({.name = title, .what = help.what, .next = help.next}, min, max);
}

void GraphEditor::ExplainInputPin(const model::Node& node,
                                  const InputSpec& spec,
                                  ImVec2 min,
                                  ImVec2 max)
{
    if (HelpIsShowing() && PointerIsOn(min, max))
        ExplainCanvasArea(InputPinHelp(node, spec), min, max);
}

void GraphEditor::ExplainOutputPin(const model::Node& node, int output, ImVec2 min, ImVec2 max)
{
    if (!HelpIsShowing() || !PointerIsOn(min, max))
        return;

    const auto outputs = model::Outputs(node);
    const std::string name = OutputLabel(outputs[static_cast<size_t>(output)].name);
    ExplainCanvasArea({.name = name, .what = model::OutputHelp(node, output)}, min, max);
}

void GraphEditor::ExplainHoveredWire(const model::Graph& graph, NodeContext& context)
{
    const auto found = m_wires.find(m_hoveredWire);
    if (!HelpIsShowing() || m_hoveredWire == 0 || found == m_wires.end())
        return;

    const model::Wire& wire = found->second;
    const model::Node* from = graph.Find(wire.fromNode);
    const model::Node* to = graph.Find(wire.toNode);
    if (from == nullptr || to == nullptr)
        return;

    const auto kind = model::OutputKind(*from, wire.fromOutput);
    const std::string what = std::string("Carries ") + (kind ? Carried(*kind) : "something") +
                             " from " + NodeTitle(*from, context) + " to " +
                             NodeTitle(*to, context) + ".";

    constexpr float kReach = 8.f; // the box stands clear of the wire by this much
    const ImVec2 at = ImGui::GetMousePos();
    ExplainCanvasArea(
        {.name = "Wire",
         .what = what,
         .next = "Click it and press Delete to remove it, or click it with Option held."},
        ImVec2(at.x - kReach, at.y - kReach), ImVec2(at.x + kReach, at.y + kReach));
}

} // namespace gv::app
