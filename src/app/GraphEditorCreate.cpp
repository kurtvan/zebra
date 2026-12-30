// Making things on the node canvas: the right-click Add menu (nodes/AddMenu.hpp is its data), wires dragged out
// of pins (new ones, and wires picked up by their input end), and files dropped from the library or Finder.

#include "app/GraphEditor.hpp"

#include "app/GraphEditorLook.hpp"
#include "app/Help.hpp"
#include "app/Shell.hpp"
#include "app/Widgets.hpp"
#include "app/WireLook.hpp"
#include "app/macos/FileDialog.hpp"
#include "app/nodes/AddMenu.hpp"
#include "library/LibraryPane.hpp"

#include <imgui_internal.h>
#include <imgui_node_editor.h>
#include <imgui_stdlib.h>

#include <algorithm>

namespace ed = ax::NodeEditor;

namespace gv::app {

namespace {

/// The errors' messages, one per line.
auto JoinErrorMessages(const std::vector<model::GraphError>& errors) -> std::string
{
    std::string text;
    for (const auto& error : errors)
        text += (text.empty() ? "" : "\n") + error.message;
    return text;
}

void ShowAddEntryTooltip(const AddEntry& entry)
{
    const model::NodeHelp help = HelpOf(entry);
    ExplainItem({.name = entry.item->label, .what = help.what, .next = help.next});
}

} // namespace

// --- The Add menu -------------------------------------------------------------------------------------

void GraphEditor::DrawAddMenu(AppActions& actions, const model::Graph& graph, int scene)
{
    if (!ImGui::BeginPopup("add-node"))
        return;
    if (ImGui::IsWindowAppearing())
    {
        m_addSearch.clear();
        m_addSelected = 0;
        ImGui::SetKeyboardFocusHere(); // typing searches straight away
    }
    ImGui::TextColored(kDim, "Add");

    // Typing lists the matching items of every folder: Enter adds the selected one (the arrow keys move
    // it), Esc clears the search and a second Esc closes the menu.
    const std::vector<AddEntry> entries = AddMenuEntries(graph);
    const bool enter = DrawAddSearchField();
    if (!m_addSearch.empty())
        DrawAddSearchResults(actions, scene, entries, enter);
    else
        DrawAddFolders(actions, scene, entries);
    ImGui::EndPopup();
}

auto GraphEditor::DrawAddSearchField() -> bool
{
    const std::string before = m_addSearch;
    const bool escape = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    ImGui::SetNextItemWidth(12.f * ImGui::GetFontSize());
    const bool enter = ImGui::InputTextWithHint("##add-search", "Type to search", &m_addSearch,
                                                ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_EscapeClearsAll |
                                                    ImGuiInputTextFlags_CallbackHistory); // the field keeps the arrow keys
    if (ImGui::IsItemActive())
    {
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow))
            ++m_addSelected;
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow))
            --m_addSelected;
    }
    if (m_addSearch != before)
        m_addSelected = 0;
    if (escape && before.empty())
        ImGui::CloseCurrentPopup();
    return enter;
}

void GraphEditor::DrawAddSearchResults(AppActions& actions, int scene, const std::vector<AddEntry>& entries, bool enter)
{
    const std::vector<AddEntry> found = SearchAddMenu(entries, m_addSearch);
    m_addSelected = std::clamp(m_addSelected, 0, std::max(0, static_cast<int>(found.size()) - 1));
    if (found.empty())
        ImGui::TextColored(kDim, "Nothing matches");
    else if (enter)
    {
        AddEntryNode(actions, scene, found[static_cast<std::size_t>(m_addSelected)]);
        ImGui::CloseCurrentPopup();
    }
    for (int i = 0; i < static_cast<int>(found.size()); ++i)
    {
        const AddEntry& entry = found[static_cast<std::size_t>(i)];
        ImGui::PushID(i);
        if (ImGui::Selectable(entry.item->label, i == m_addSelected))
            AddEntryNode(actions, scene, entry);
        ShowAddEntryTooltip(entry);
        ImGui::SameLine(0.f, 2.f * ImGui::GetFontSize());
        ImGui::TextColored(kDim, "%s", AddFolderName(entry.ui->folder));
        ImGui::PopID();
    }
}

void GraphEditor::DrawAddFolders(AppActions& actions,
                                 int scene,
                                 const std::vector<AddEntry>& entries,
                                 std::optional<AddFolder> parent)
{
    // Browsing: a submenu per folder that has something to add.
    for (AddFolder folder : ShownAddFolders(entries))
    {
        if (ParentAddFolder(folder) != parent)
            continue;

        const bool open = ImGui::BeginMenu(AddFolderName(folder));

        // The folder is still the last item when its submenu is open.
        ExplainItemWithOption({.name = AddFolderName(folder), .what = AddFolderHelp(folder)});

        if (!open)
            continue;

        DrawAddFolders(actions, scene, entries, folder);
        DrawAddFolderItems(actions, scene, entries, folder);
        ImGui::EndMenu();
    }
}

void GraphEditor::DrawAddFolderItems(AppActions& actions,
                                     int scene,
                                     const std::vector<AddEntry>& entries,
                                     AddFolder folder)
{
    for (const AddEntry& entry : entries)
    {
        if (entry.ui->folder != folder)
            continue;

        if (ImGui::MenuItem(entry.item->label))
            AddEntryNode(actions, scene, entry);

        ShowAddEntryTooltip(entry);
    }
}

void GraphEditor::AddEntryNode(AppActions& actions, int scene, const AddEntry& entry)
{
    AddNodeAt(actions, scene, entry.ui->type, m_addAt, entry.item->configure);
}

void GraphEditor::AddNodeAt(AppActions& actions, int scene, model::NodeType type, ImVec2 at, const std::function<void(model::Node&)>& configure)
{
    auto errors = actions.EditGraph(
        scene,
        [&](model::Graph& graph) {
            const std::string id = model::AddNode(graph, type, at.x, at.y);
            if (configure)
                configure(*graph.Find(id));
            if (type == model::NodeType::MilkdropPreset)
                model::WireToAudioIn(graph, id); // a new preset hears the scene's audio
        },
        std::string("Add ") + model::DisplayName(type));
    if (!errors.empty())
        ShowErrors(std::move(errors));
}

// --- Dragging wires -----------------------------------------------------------------------------------

void GraphEditor::TrackWireDrag(AppActions& actions, int scene, const model::Graph& graph)
{
    m_hoverErrorNodes.clear();
    m_hoverTooltip.clear();
    OpenFoldUnderWire();

    // The editor's own line is hidden: DrawMovingWire draws the wire being dragged, routed like
    // the others (a moved wire from its source), in m_movingColor.
    if (ed::BeginCreate(kInvisible, 2.f))
        FollowDraggedPins(actions, scene, graph, QueryDraggedPins());
    else
        ForgetWireDrag();

    ed::EndCreate();

    DrawMovingWire();
}

void GraphEditor::OpenFoldUnderWire()
{
    if (!m_dragStart)
        return;

    const auto isUnderMouse = [&](const ClosedFoldRow& row) {
        const bool isOnTop = row.node == m_nodeUnderMouse;
        return isOnTop && ImRect(row.min, row.max).Contains(m_mouseCanvas);
    };
    const auto row = std::ranges::find_if(m_closedFoldRows, isUnderMouse);

    if (row == m_closedFoldRows.end())
        return;

    m_hoverTooltip = "Let go to open " + row->heading + ".";

    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        m_openFolds.insert(row->key);
}

auto GraphEditor::QueryDraggedPins() -> DraggedPins
{
    DraggedPins pins;
    ed::PinId a;
    ed::PinId b;
    if (ed::QueryNewLink(&a, &b))
    {
        pins.overPin = true;
        if (auto it = m_pins.find(a.Get()); it != m_pins.end())
            pins.start = &it->second;
        if (auto it = m_pins.find(b.Get()); it != m_pins.end())
            pins.target = &it->second;
    }
    else if (ed::QueryNewNode(&a))
    {
        if (auto it = m_pins.find(a.Get()); it != m_pins.end())
            pins.start = &it->second;
    }
    return pins;
}

void GraphEditor::FollowDraggedPins(AppActions& actions, int scene, const model::Graph& graph, const DraggedPins& pins)
{
    const Pin* start = pins.start;
    const Pin* target = pins.target;
    m_dragEnd = pins.overPin && target != nullptr ? target->center : m_mouseCanvas;
    m_dragEndNode = pins.overPin && target != nullptr && start != nullptr && target->output != start->output ? target->node : std::string();

    // Dragging from a wired input picks up that wire.
    const model::Wire* wire = start != nullptr && !start->output ? graph.WireInto(start->node, start->input, start->texture) : nullptr;
    if (wire != nullptr)
        PickUpWire(actions, scene, graph, *wire, pins);
    else if (start != nullptr)
        DragNewWire(actions, scene, graph, *start, pins.overPin ? target : nullptr);
}

void GraphEditor::PickUpWire(AppActions& actions,
                             int scene,
                             const model::Graph& graph,
                             const model::Wire& wire,
                             const DraggedPins& pins)
{
    m_moving = wire;
    m_dragGraph = graph;
    model::Disconnect(*m_dragGraph, wire.toNode, wire.toInput, wire.textureName);
    model::FollowWires(*m_dragGraph);

    const auto source = m_pins.find(OutputKey(wire.fromNode, wire.fromOutput));
    if (source != m_pins.end())
        m_dragStart = source->second;

    MovePickedUpWire(actions, scene, pins.overPin ? pins.target : nullptr);
}

void GraphEditor::DragNewWire(AppActions& actions,
                              int scene,
                              const model::Graph& graph,
                              const Pin& start,
                              const Pin* target)
{
    m_moving.reset();
    m_dragGraph.reset();
    m_dragStart = start;
    m_movingColor = CurrentTheme().wireDragged;
    if (target == nullptr)
        return;

    const Pin out = start.output ? start : *target;
    const Pin in = start.output ? *target : start;
    std::vector<model::GraphError> errors = NewWireErrors(graph, start, *target);
    if (!errors.empty())
    {
        RefuseDraggedWire(std::move(errors));
        return;
    }

    m_movingColor = kGreen;
    if (!ed::AcceptNewItem(kInvisible, 3.f))
        return;

    const auto connect = [&](model::Graph& g) {
        model::Connect(g, out.node, in.node, in.input, in.texture, out.outputIndex);
    };
    auto refused = actions.EditGraph(scene, connect, "Connect");
    if (!refused.empty())
        ShowErrors(std::move(refused));
}

auto GraphEditor::NewWireErrors(const model::Graph& graph, const Pin& start, const Pin& target)
    -> std::vector<model::GraphError>
{
    if (start.output == target.output)
    {
        return {{"", start.output
                         ? "Both ends are outputs: wire an output (right) to an input (left)."
                         : "Both ends are inputs: wire an output (right) to an input (left)."}};
    }

    const Pin& out = start.output ? start : target;
    const Pin& in = start.output ? target : start;
    return model::ConnectErrors(graph, out.node, in.node, in.input, in.texture, out.outputIndex);
}

void GraphEditor::MovePickedUpWire(AppActions& actions, int scene, const Pin* target)
{
    const model::Wire wire = *m_moving;
    if (target == nullptr)
    {
        DisconnectOnRelease(actions, scene, wire);
        return;
    }

    const bool home = !target->output && target->node == wire.toNode &&
                      target->input == wire.toInput && target->texture == wire.textureName;
    std::vector<model::GraphError> errors;
    if (target->output)
        errors.push_back({"", "Drop the wire on an input, or on empty canvas to disconnect it."});
    else if (!home)
        errors = model::ConnectErrors(*m_dragGraph, wire.fromNode, target->node, target->input,
                                      target->texture, wire.fromOutput);

    if (!errors.empty())
    {
        RefuseDraggedWire(std::move(errors));
        return;
    }

    m_movingColor = kGreen;
    if (!ed::AcceptNewItem(kInvisible, 3.f) || home)
        return;

    const Pin to = *target;
    const auto move = [&](model::Graph& g) {
        model::Disconnect(g, wire.toNode, wire.toInput, wire.textureName);
        model::Connect(g, wire.fromNode, to.node, to.input, to.texture, wire.fromOutput);
    };
    auto refused = actions.EditGraph(scene, move, "Move Wire");
    if (!refused.empty())
        ShowErrors(std::move(refused));
}

void GraphEditor::DisconnectOnRelease(AppActions& actions, int scene, const model::Wire& wire)
{
    const model::Node* from = m_dragGraph->Find(wire.fromNode);
    const auto kind = from != nullptr ? model::OutputKind(*from, wire.fromOutput) : std::nullopt;
    m_movingColor = FadeColor(WireColor(kind.value_or(model::PortKind::Picture)), 0.6f);
    m_hoverTooltip = "Let go to disconnect.";
    if (!ed::AcceptNewItem(kInvisible, 3.f))
        return;

    const auto disconnect = [&](model::Graph& g) {
        model::Disconnect(g, wire.toNode, wire.toInput, wire.textureName);
    };
    actions.EditGraph(scene, disconnect, "Disconnect Wire");
}

void GraphEditor::RefuseDraggedWire(std::vector<model::GraphError> errors)
{
    m_movingColor = kRed;
    ed::RejectNewItem(kInvisible, 2.f);
    m_hoverTooltip = JoinErrorMessages(errors);
    for (const auto& error : errors)
        m_hoverErrorNodes.push_back(error.nodeId);
    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        ShowErrors(std::move(errors));
}

void GraphEditor::ForgetWireDrag()
{
    m_dragStart.reset();
    m_moving.reset();
    m_dragGraph.reset();
}

void GraphEditor::DrawMovingWire()
{
    if (!m_dragStart)
        return;
    // Routed like the wires, round the nodes, from an output to an input: the pointer (or the pin under it)
    // stands in for the end not reached yet. On top of everything, in screen space, clipped to the canvas.
    // A picked-up wire leaves from its own point on its output's pill.
    const int start = WireBoxOf(m_dragStart->node);
    const int end = WireBoxOf(m_dragEndNode);
    ImVec2 from = m_dragStart->center;
    if (auto it = m_moving ? m_wireFrom.find(WireKey(*m_moving)) : m_wireFrom.end(); it != m_wireFrom.end())
        from = it->second;
    const WireEnds ends = m_dragStart->output ? WireEnds{from, m_dragEnd, start, end} : WireEnds{m_dragEnd, from, end, start};
    std::vector<ImVec2> line = RouteWires(m_wireBoxes, {ends}).front();
    for (ImVec2& point : line)
        point = ed::CanvasToScreen(point);
    const ImU32 color = ImGui::GetColorU32(m_movingColor);
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    draw->PushClipRect(m_canvasMin, m_canvasMax, true);
    draw->AddPolyline(line.data(), static_cast<int>(line.size()), color, ImDrawFlags_None, 3.f);
    draw->AddCircleFilled(ed::CanvasToScreen(m_dragEnd), 4.f, color);
    draw->PopClipRect();
}

// --- Dropped files ------------------------------------------------------------------------------------

void GraphEditor::AcceptLibraryDrop(ShellState& state, AppActions& actions, int scene, const model::Graph& graph, ImVec2 min, ImVec2 max)
{
    if (!ImGui::BeginDragDropTargetCustom(ImRect(min, max), ImGui::GetID("graph-drop")))
        return;
    const model::Node* target = graph.Find(m_nodeUnderMouse);
    for (const char* kind : kMediaDragPayloads)
    {
        const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kind);
        if (payload == nullptr)
            continue;
        const std::filesystem::path file = static_cast<const char*>(payload->Data);
        auto edited = state.document->Get();
        if (target != nullptr && library::UseMediaFile(edited, scene, target->id, file))
            actions.Edit(std::move(edited), std::string("Change ") + model::DisplayName(target->type));
        else
            DropFiles(state, actions, scene, {file});
    }
    ImGui::EndDragDropTarget();
}

void GraphEditor::DropFiles(ShellState& state,
                            AppActions& actions,
                            int scene,
                            const std::vector<std::filesystem::path>& files)
{
    auto edited = state.document->Get();

    if (scene < 0 || scene >= static_cast<int>(edited.scenes.size()))
        return;

    auto& graph = edited.scenes[static_cast<size_t>(scene)].graph;
    const ImVec2 at = DropPosition(graph);
    const int added = AddDroppedNodes(edited, scene, files, at);

    if (added > 0 && model::ValidateGraph(graph).empty())
        actions.Edit(std::move(edited), added == 1 ? "Drop File" : "Drop Files");
}

auto GraphEditor::DropPosition(const model::Graph& graph) const -> ImVec2
{
    const bool droppedOnGraph = m_hovered && !m_editorViewShown && !m_shows3D;

    if (droppedOnGraph || graph.nodes.empty())
        return m_mouseCanvas;

    // Left of the scene's nodes.
    const auto left = std::ranges::min_element(graph.nodes, {}, &model::Node::x);
    return ImVec2(left->x - 280.f, left->y);
}

auto GraphEditor::AddDroppedNodes(model::Performance& show,
                                  int scene,
                                  const std::vector<std::filesystem::path>& files,
                                  ImVec2 at) const -> int
{
    int added = 0;

    for (const auto& file : files)
    {
        const std::string node = library::AddMediaNode(show, scene, at.x, at.y, file);

        if (node.empty())
            continue;

        WireInDroppedNode(show.scenes[static_cast<size_t>(scene)].graph, node);
        added++;
        at.y += 60.f; // several files: a staggered column
        at.x += 30.f;
    }
    return added;
}

} // namespace gv::app
