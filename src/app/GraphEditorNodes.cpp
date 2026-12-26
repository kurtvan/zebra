// The node canvas's nodes and pins: each node's box with its coloured title bar (status dot, title, expand
// arrow, output pin), and the pins wires attach to. A node's body comes from its NodeUi (nodes/NodeUi.hpp).

#include "app/GraphEditor.hpp"

#include "app/GraphEditorLook.hpp"
#include "app/Widgets.hpp"
#include "app/WireLook.hpp"
#include "common/Profiler.hpp"
#include "model/nodes/NodeDef.hpp"

#include <imgui_node_editor.h>

#include <algorithm>
#include <cctype>

namespace ed = ax::NodeEditor;

namespace gv::app {

namespace {

constexpr float kPinSize = 12.f;
constexpr float kArrowWidth = 14.f;

/// `text`, shortened with "..." to fit `width`.
auto ShortenToFit(std::string text, float width) -> std::string
{
    if (ImGui::CalcTextSize(text.c_str()).x <= width)
        return text;
    while (!text.empty() && ImGui::CalcTextSize((text + "...").c_str()).x > width)
        text.pop_back();
    return text + "...";
}

} // namespace

auto OutputLabel(std::string_view name) -> std::string
{
    std::string label(name);
    if (!label.empty())
        label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));
    return label;
}

void GraphEditor::DrawNodes(const model::Graph& graph, NodeContext& context)
{
    const std::set<std::string> outlined = OutlinedNodes();
    m_nodeUnderMouse.clear();
    for (const auto& node : graph.nodes)
    {
        const uint64_t key = NodeKey(node.id);
        m_nodeIds[key] = node.id;
        PushNodePosition(node);
        const bool red = outlined.count(node.id) > 0;
        if (red)
        {
            ed::PushStyleColor(ed::StyleColor_NodeBorder, kRed);
            ed::PushStyleVar(ed::StyleVar_NodeBorderWidth, 2.5f);
        }
        DrawNode(node, context);
        if (red)
        {
            ed::PopStyleVar();
            ed::PopStyleColor();
        }
        const ImVec2 at = ed::GetNodePosition(key);
        const ImVec2 extent = ed::GetNodeSize(key);
        if (m_mouseCanvas.x >= at.x && m_mouseCanvas.y >= at.y && m_mouseCanvas.x < at.x + extent.x && m_mouseCanvas.y < at.y + extent.y)
            m_nodeUnderMouse = node.id; // the last one drawn is on top
    }
}

auto GraphEditor::OutlinedNodes() const -> std::set<std::string>
{
    std::set<std::string> outlined(m_hoverErrorNodes.begin(), m_hoverErrorNodes.end());
    if (m_errors)
    {
        for (const auto& error : m_errors->errors)
            outlined.insert(error.nodeId);
    }
    return outlined;
}

void GraphEditor::PushNodePosition(const model::Node& node)
{
    const ImVec2 position(node.x, node.y);
    auto pushed = m_canvas->pushed.find(node.id);
    if (pushed == m_canvas->pushed.end() || pushed->second.x != position.x || pushed->second.y != position.y)
    {
        ed::SetNodePosition(NodeKey(node.id), position); // new, undone, or moved by an edit
        m_canvas->pushed[node.id] = position;
    }
}

void GraphEditor::DrawNode(const model::Node& node, NodeContext& context)
{
    // Named by type, so a trace adds up what each kind of node costs to draw.
    profiler::Zone zone(model::Def(node.type).displayName);

    const uint64_t key = NodeKey(node.id);
    const ImVec4 padding = ed::GetStyle().NodePadding;
    context.width = Ui(node.type).width - padding.x - padding.z;
    const auto inputs = NodeInputs(node, context);
    const bool titleOnly = !node.expanded; // before the title's arrow can change it
    ExplainNode(node, context);

    ed::BeginNode(key);
    const float titleTop = ImGui::GetCursorScreenPos().y;
    const float titleBottom = titleTop + DrawTitleRow(node, context, inputs);
    DrawOutputRows(node, context);

    if (!titleOnly)
    {
        ImGui::Dummy(ImVec2(0.f, 1.f));
        DrawNodePreview(node, context);
        ImGui::PushItemWidth(context.width);
        DrawNodeBody(node, context);
        ImGui::PopItemWidth();
    }

    ed::EndNode();
    PaintTitleBar(node, titleOnly, titleBottom);
}

void GraphEditor::PaintTitleBar(const model::Node& node, bool titleOnly, float titleBottom)
{
    const uint64_t key = NodeKey(node.id);
    ImDrawList* draw = ed::GetNodeBackgroundDrawList(key);
    if (draw == nullptr)
        return;

    const ImVec2 at = ed::GetNodePosition(key);
    const ImVec2 extent = ed::GetNodeSize(key);
    if (extent.x <= 0.f)
        return;

    const Theme& theme = CurrentTheme();
    const ImU32 color = ImGui::GetColorU32(theme.*Ui(node.type).header);
    const float rounding = theme.nodeRounding;
    if (titleOnly)
    {
        draw->AddRectFilled(at, ImVec2(at.x + extent.x, at.y + extent.y), color, rounding);
        return;
    }

    const float bottom = std::min(titleBottom + 4.f, at.y + extent.y);
    const ImVec2 corner(at.x + extent.x, bottom);
    draw->AddRectFilled(at, corner, color, rounding, ImDrawFlags_RoundCornersTop);
}

// --- The title bar ------------------------------------------------------------------------------------

auto GraphEditor::DrawTitleRow(const model::Node& node,
                               NodeContext& context,
                               const std::vector<InputSpec>& inputs) -> float
{
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float height = TitleRowHeight(node, inputs);

    // Collapsed nodes keep their input pins, in a row before the title.
    if (!node.expanded)
    {
        for (const auto& spec : inputs)
        {
            DrawPin(node, false, &spec, spec.kind, height);
            ImGui::SameLine(0.f, 2.f);
        }
    }

    DrawStatusDot(node, context, height);
    DrawCostBadge(node, ImVec2(start.x + context.width, start.y));

    // A single output's pin is on the title row; several have rows of their own (DrawOutputRows).
    const auto outputs = model::Outputs(node);
    const auto output = outputs.size() == 1 ? std::optional(outputs[0].kind) : std::nullopt;
    const float switchWidth = PreviewSwitchWidth(node);
    const float right = switchWidth + kArrowWidth + (output ? 4.f + kPinSize : 0.f);
    DrawTitleText(node, context, start, right, height);

    // The preview's switch, expand / collapse, then the output pin, at the right edge.
    ImGui::SameLine();
    ImGui::SetCursorScreenPos(ImVec2(start.x + context.width - right, start.y));

    if (switchWidth > 0.f)
    {
        DrawPreviewSwitch(node, context, height);
        ImGui::SameLine(0.f, 0.f);
    }

    DrawExpandArrow(node, context, height);

    if (!output)
        return height;

    ImGui::SameLine(0.f, 4.f);
    DrawPin(node, true, nullptr, *output, height);
    return height;
}

auto GraphEditor::TitleRowHeight(const model::Node& node, const std::vector<InputSpec>& inputs) const -> float
{
    // The row grows to fit a pin's pill (the output's, or a collapsed node's inputs'); the rest stays centred.
    const float frame = ImGui::GetFrameHeight();
    const bool titlePin = model::Outputs(node).size() == 1;
    float height =
        titlePin ? PinRowHeight(frame, WiresAt(node, true, nullptr), PinSide::Right) : frame;

    if (!node.expanded)
    {
        for (const auto& spec : inputs)
            height = std::max(height, PinRowHeight(frame, WiresAt(node, false, &spec), PinSide::Left));
    }
    return height;
}

void GraphEditor::DrawStatusDot(const model::Node& node, NodeContext& context, float height)
{
    const NodeStatus status = NodeStatusOf(node, context);
    const ImVec2 dot = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(10.f, height));
    ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(dot.x + 5.f, dot.y + height * 0.5f), 4.f, ImGui::GetColorU32(StateColor(status.state)));
    if (!status.tooltip.empty())
        context.Tooltip(status.tooltip.c_str());
    ImGui::SameLine(0.f, 6.f);
}

void GraphEditor::DrawTitleText(const model::Node& node,
                                NodeContext& context,
                                ImVec2 start,
                                float right,
                                float height)
{
    const float left = ImGui::GetCursorScreenPos().x;
    const float available = start.x + context.width - right - left - 4.f;
    const std::string full = NodeTitle(node, context);
    const std::string title = ShortenToFit(full, std::max(available, 10.f));

    const float top = start.y + (height - ImGui::GetFrameHeight()) * 0.5f;
    ImGui::SetCursorScreenPos(ImVec2(left, top));
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(title.c_str());

    const bool isShortened = title != full;
    if (isShortened && !HelpIsShowing()) // the node's own help starts with its full name
        context.Tooltip(full.c_str());
}

void GraphEditor::DrawExpandArrow(const model::Node& node, NodeContext& context, float height)
{
    const ImVec2 arrow = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton("##expand", ImVec2(kArrowWidth, height)))
        context.EditOnce(node, node.expanded ? "Collapse Node" : "Expand Node", [](model::Node& n) { n.expanded = !n.expanded; });
    const ImU32 arrowColor = ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : kDim);
    const ImVec2 c(arrow.x + kArrowWidth * 0.5f, arrow.y + height * 0.5f);
    if (node.expanded)
        ImGui::GetWindowDrawList()->AddTriangleFilled(ImVec2(c.x - 4.f, c.y - 2.f), ImVec2(c.x + 4.f, c.y - 2.f), ImVec2(c.x, c.y + 3.f), arrowColor);
    else
        ImGui::GetWindowDrawList()->AddTriangleFilled(ImVec2(c.x - 2.f, c.y - 4.f), ImVec2(c.x - 2.f, c.y + 4.f), ImVec2(c.x + 3.f, c.y), arrowColor);
    context.Tooltip(node.expanded ? "Collapse to the title bar" : "Expand");
}

// --- Pins ---------------------------------------------------------------------------------------------

void GraphEditor::DrawOutputRows(const model::Node& node, NodeContext& context)
{
    const auto outputs = model::Outputs(node);
    if (outputs.size() < 2)
        return;

    const float frame = ImGui::GetFrameHeight();
    const float left = ImGui::GetCursorScreenPos().x;

    for (int index = 0; index < static_cast<int>(outputs.size()); ++index)
    {
        const model::OutputDef& output = outputs[static_cast<size_t>(index)];
        const float height =
            PinRowHeight(frame, WiresAt(node, true, nullptr, index), PinSide::Right);
        const std::string name = OutputLabel(output.name);
        const float nameWidth = ImGui::CalcTextSize(name.c_str()).x;
        const float top = ImGui::GetCursorScreenPos().y;

        // Right-aligned, so the pins line up down the node's right edge.
        const float nameLeft = left + context.width - kPinSize - 4.f - nameWidth;
        ImGui::SetCursorScreenPos(ImVec2(nameLeft, top + (height - frame) * 0.5f));
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(kDim, "%s", name.c_str());

        ImGui::SetCursorScreenPos(ImVec2(left + context.width - kPinSize, top));
        DrawPin(node, true, nullptr, output.kind, height, index);
        ImGui::SetCursorScreenPos(ImVec2(left, top + height));
    }
    ImGui::Dummy(ImVec2(0.f, 0.f));
}

auto GraphEditor::MakePin(const model::Node& node,
                          bool output,
                          const InputSpec* spec,
                          model::PortKind kind,
                          int outputIndex) -> Pin
{
    Pin pin;
    pin.node = node.id;
    pin.output = output;
    pin.kind = kind;
    pin.outputIndex = outputIndex;

    if (spec != nullptr)
    {
        pin.input = spec->input;
        pin.texture = spec->texture;
    }
    return pin;
}

void GraphEditor::DrawPin(const model::Node& node,
                          bool output,
                          const InputSpec* spec,
                          model::PortKind kind,
                          float height,
                          int outputIndex)
{
    Pin pin = MakePin(node, output, spec, kind, outputIndex);
    const uint64_t key = PinKey(pin);
    const bool accepts = Accepts(*m_graph, pin);
    const int wires = WiresAt(node, output, spec, outputIndex);
    const PinSide side = output ? PinSide::Right : PinSide::Left;

    ed::BeginPin(key, output ? ed::PinKind::Output : ed::PinKind::Input);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(kPinSize, height));
    const ImVec2 center(at.x + kPinSize * 0.5f, at.y + height * 0.5f);

    pin.center = center;
    pin.side = side;
    pin.wires = wires;
    m_pins[key] = std::move(pin);

    // Several wires: a pill with a point for each (DrawWires). Hover and drop on the whole pill.
    const PinShape shape = PinPill(center, wires, side);
    constexpr float kPinReach = 2.f; //!< How far round the dot or pill the pointer still finds the pin.
    ed::PinPivotRect(center, center);
    const ImVec2 min(shape.min.x - kPinReach, shape.min.y - kPinReach);
    const ImVec2 max(shape.max.x + kPinReach, shape.max.y + kPinReach);
    ed::PinRect(min, max);
    ed::EndPin();

    if (output)
        ExplainOutputPin(node, outputIndex, min, max);
    else
        ExplainInputPin(node, *spec, min, max);

    const ImVec4 color = FadeColor(WireColor(kind), accepts ? 1.f : 0.25f);
    DrawPinShape(ImGui::GetWindowDrawList(), center, kind, wires, shape, ImGui::GetColorU32(color));
}

auto GraphEditor::WiresAt(const model::Node& node,
                          bool output,
                          const InputSpec* spec,
                          int outputIndex) const -> int
{
    const auto endsHere = [&](const model::Wire& wire) {
        if (output)
            return wire.fromNode == node.id && wire.fromOutput == outputIndex;

        const bool intoNode = spec != nullptr && wire.toNode == node.id;
        return intoNode && model::WireInput(*m_graph, wire) == spec->input &&
               wire.textureName == spec->texture;
    };
    return static_cast<int>(std::ranges::count_if(m_graph->wires, endsHere));
}

} // namespace gv::app
