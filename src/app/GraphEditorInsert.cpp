// Dropping a node on a wire: which node is being carried (dragged on the canvas, or in from the
// Library), the wire it's over, lit with a tip, and the edit when it's let go. Which pins it takes is
// model/WireInsert.hpp; which wires it's over is app/WireDrop.hpp.

#include "app/GraphEditor.hpp"

#include "app/GraphEditorLook.hpp"
#include "app/Shell.hpp"
#include "app/Widgets.hpp"
#include "app/WireDrop.hpp"
#include "library/LibraryPane.hpp"

#include <imgui_internal.h>
#include <imgui_node_editor.h>

#include <cmath>

namespace ed = ax::NodeEditor;

namespace gv::app {

namespace {

constexpr float kMovedDistance = 1.f;   //!< Canvas units; less is the editor rounding a position.
constexpr float kNewNodeHeight = 120.f; //!< A node from the Library isn't measured yet.

/// The media file being dragged from the Library, or empty.
auto DraggedLibraryFile() -> std::filesystem::path
{
    const ImGuiPayload* payload = ImGui::GetDragDropPayload();

    if (payload == nullptr)
        return {};

    for (const char* kind : kMediaDragPayloads)
    {
        if (payload->IsDataType(kind))
            return static_cast<const char*>(payload->Data);
    }
    return {};
}

} // namespace

void GraphEditor::FindCarriedNode(const ShellState& state, int scene, const model::Graph& graph)
{
    const std::string before = m_carried ? m_carried->node : std::string();
    m_carried = FindLibraryNode(state, scene, graph);

    if (!m_carried)
        m_carried = FindDraggedNode(graph);

    // What fits is remembered for as long as the same node is carried.
    if (!m_carried || m_carried->node != before)
        m_fits.clear();
}

auto GraphEditor::FindDraggedNode(const model::Graph& graph) const -> std::optional<CarriedNode>
{
    std::string dragged;
    int count = 0;

    for (const auto& node : graph.nodes)
    {
        const auto saved = m_canvas->pushed.find(node.id);

        if (saved == m_canvas->pushed.end())
            continue;

        const ImVec2 at = ed::GetNodePosition(NodeKey(node.id));
        const bool moved = std::abs(at.x - saved->second.x) > kMovedDistance ||
                           std::abs(at.y - saved->second.y) > kMovedDistance;

        if (!moved)
            continue;

        dragged = node.id;
        ++count;
    }

    if (count != 1 || !model::CanTakeWire(graph, dragged))
        return std::nullopt;

    const ImVec2 at = ed::GetNodePosition(NodeKey(dragged));
    const ImVec2 extent = ed::GetNodeSize(NodeKey(dragged));
    const WireBox box{at, ImVec2(at.x + extent.x, at.y + extent.y)};
    return CarriedNode{&graph, dragged, box, false};
}

auto GraphEditor::FindLibraryNode(const ShellState& state, int scene, const model::Graph& graph)
    -> std::optional<CarriedNode>
{
    const std::filesystem::path file = DraggedLibraryFile();
    const ImVec2 mouse = ed::CanvasToScreen(m_mouseCanvas);
    const bool overCanvas = ImRect(m_canvasMin, m_canvasMax).Contains(mouse);

    if (file.empty())
        m_libraryNode.reset();

    if (file.empty() || !overCanvas)
        return std::nullopt;

    LoadLibraryNode(state, scene, file);

    const model::Graph& with = m_libraryNode->show.scenes[static_cast<size_t>(scene)].graph;
    const model::Node* node = with.Find(m_libraryNode->node);

    // Dropped on a node of its own kind, the file changes that node instead (AcceptLibraryDrop).
    const model::Node* under = graph.Find(m_nodeUnderMouse);
    const bool replaces = node != nullptr && under != nullptr && under->type == node->type;

    if (node == nullptr || replaces || !model::CanTakeWire(with, node->id))
        return std::nullopt;

    const ImVec2 half(Ui(node->type).width * 0.5f, kNewNodeHeight * 0.5f);
    const WireBox box{ImVec2(m_mouseCanvas.x - half.x, m_mouseCanvas.y - half.y),
                      ImVec2(m_mouseCanvas.x + half.x, m_mouseCanvas.y + half.y)};
    return CarriedNode{&with, node->id, box, true};
}

void GraphEditor::LoadLibraryNode(const ShellState& state,
                                  int scene,
                                  const std::filesystem::path& file)
{
    const bool loaded =
        m_libraryNode && m_libraryNode->file == file && m_libraryNode->scene == m_sceneId;

    if (loaded)
        return;

    LibraryNode added{file, m_sceneId, state.document->Get(), {}};
    added.node = library::AddMediaNode(added.show, scene, 0.f, 0.f, file);
    m_libraryNode = std::move(added);
}

auto GraphEditor::CarriedBoxIndex() const -> int
{
    if (!m_carried || m_carried->fromLibrary)
        return -1;

    return WireBoxOf(m_carried->node);
}

void GraphEditor::ChooseWireDrop(const std::vector<DrawnWire>& drawn)
{
    m_wireDrop.reset();

    const ImGuiIO& io = ImGui::GetIO();
    const bool justMoving = io.KeySuper || io.KeyCtrl;

    if (!m_carried)
        return;

    for (const size_t i : WiresToTry(m_carried->box, m_wireLines, justMoving))
    {
        const model::Wire& wire = m_wires[drawn[i].key];
        auto [fit, unchecked] = m_fits.try_emplace(drawn[i].key);

        if (unchecked)
            fit->second = model::FindInsertion(*m_carried->graph, m_carried->node, wire);

        if (!fit->second)
            continue;

        m_wireDrop =
            WireDrop{m_carried->node, wire, *fit->second, drawn[i].key, m_carried->fromLibrary};
        return;
    }
}

void GraphEditor::TellWireDrop(NodeContext& context)
{
    if (!m_wireDrop)
        return;

    const model::Node* node = m_carried->graph->Find(m_wireDrop->node);

    if (node == nullptr)
        return;

    std::string input;

    for (const InputSpec& spec : NodeInputs(*node, context))
    {
        if (spec.input == m_wireDrop->pins.input)
            input = spec.label;
    }

    const int param = m_wireDrop->pins.input - model::ParamInput(*node, 0);

    if (param >= 0)
        input = model::ParamsFor(*node)[static_cast<size_t>(param)].label;

    const auto output = model::Outputs(*node)[static_cast<size_t>(m_wireDrop->pins.output)];

    const std::string cmd = m_wireDrop->fromLibrary ? "add" : "move";

    m_hoverTooltip = "Let go to wire it in between: into " + (input.empty() ? "its input" : input) +
                     ", out of " + OutputLabel(output.name) + ". Hold Cmd to just " + cmd + " it.";
    MarkWireDropPins();
}

void GraphEditor::MarkWireDropPins() const
{
    const uint64_t in = InputKey(m_wireDrop->node, m_wireDrop->pins.input, {});
    const uint64_t out = OutputKey(m_wireDrop->node, m_wireDrop->pins.output);
    ImDrawList* draw = ImGui::GetForegroundDrawList();

    draw->PushClipRect(m_canvasMin, m_canvasMax, true);

    // A node from the Library has no pins on the canvas yet.
    for (const uint64_t key : {in, out})
    {
        const auto pin = m_pins.find(key);

        if (pin == m_pins.end())
            continue;

        const ImVec2 at = ed::CanvasToScreen(pin->second.center);
        draw->AddCircle(at, 10.f, ImGui::GetColorU32(kGreen), 0, 2.5f);
    }
    draw->PopClipRect();
}

void GraphEditor::WireInDroppedNode(model::Graph& graph, const std::string& node) const
{
    if (!m_wireDrop || !m_wireDrop->fromLibrary)
        return;

    model::InsertOnWire(graph, node, m_wireDrop->wire, m_wireDrop->pins);
}

} // namespace gv::app
