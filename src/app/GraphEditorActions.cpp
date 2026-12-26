// What the user does to the node canvas's selection: select (wires too), delete, duplicate, move and
// auto-arrange nodes, from the mouse and the keys. Every change is one graph edit, so one undo step.

#include "app/GraphEditor.hpp"

#include "app/DuplicateKey.hpp"
#include "app/Shell.hpp"
#include "model/Arrange.hpp"

#include <imgui_node_editor.h>

#include <algorithm>
#include <utility>

namespace ed = ax::NodeEditor;

namespace gv::app {

// --- Selection ----------------------------------------------------------------------------------------

void GraphEditor::SelectDuplicatedNodes(const model::Graph& graph)
{
    if (m_selectNodes.empty())
        return;
    ed::ClearSelection();
    for (const auto& id : std::exchange(m_selectNodes, {}))
    {
        if (graph.Find(id) != nullptr)
            ed::SelectNode(NodeKey(id), true);
    }
}

void GraphEditor::SelectNodesFromEditorView()
{
    if (!std::exchange(m_canvas->selectedInEditorView, false))
        return;

    ed::ClearSelection();

    for (const std::string& id : m_canvas->selectedNodes)
        ed::SelectNode(NodeKey(id), true);
}

void GraphEditor::ReadSelection()
{
    m_canvas->selectedNodes.clear();
    m_canvas->selectedLinks.clear();
    const int count = ed::GetSelectedObjectCount();
    if (count <= 0)
        return;
    std::vector<ed::NodeId> nodes(static_cast<size_t>(count));
    nodes.resize(static_cast<size_t>(ed::GetSelectedNodes(nodes.data(), count)));
    for (const auto& id : nodes)
    {
        if (auto it = m_nodeIds.find(id.Get()); it != m_nodeIds.end())
            m_canvas->selectedNodes.push_back(it->second);
    }
    std::vector<ed::LinkId> links(static_cast<size_t>(count));
    links.resize(static_cast<size_t>(ed::GetSelectedLinks(links.data(), count)));
    for (const auto& id : links)
        m_canvas->selectedLinks.push_back(id.Get());
}

void GraphEditor::SelectClickedWire()
{
    // After ed::End: the editor took the click for the bare canvas and cleared the selection.
    if (m_hoveredWire == 0 || ed::GetBackgroundClickButtonIndex() != ImGuiMouseButton_Left)
        return;
    std::vector<ed::LinkId> links;
    const ImGuiIO& io = ImGui::GetIO();
    if (io.KeySuper || io.KeyCtrl) // add to the wires that were selected, or take it out
    {
        bool found = false;
        for (uint64_t link : m_canvas->selectedLinks)
        {
            if (link == m_hoveredWire)
                found = true;
            else
                links.emplace_back(link);
        }
        if (!found)
            links.emplace_back(m_hoveredWire);
    }
    else
    {
        links.emplace_back(m_hoveredWire);
    }
    ed::SetSelection(nullptr, 0, links.data(), static_cast<int>(links.size()));
}

// --- Keys and the editor's requests -------------------------------------------------------------------

void GraphEditor::RunKeyboardShortcuts(AppActions& actions, int scene, const model::Graph& graph)
{
    const ImGuiIO& io = ImGui::GetIO();
    const Canvas& canvas = *m_canvas;
    const bool canvasFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    const bool typing = io.WantTextInput || ImGui::IsAnyItemActive();
    const bool command = io.KeySuper || io.KeyCtrl;
    const bool nodesSelected = !canvas.selectedNodes.empty();
    const bool anythingSelected = nodesSelected || !canvas.selectedLinks.empty();

    const bool deleteKey =
        canvasFocused && !typing && ImGui::IsKeyPressed(ImGuiKey_Backspace, false);
    if (deleteKey && anythingSelected)
        return Delete(actions, scene, graph, canvas.selectedNodes, canvas.selectedLinks);

    const KeyFocus focus =
        canvasFocused && !ImGui::IsAnyItemActive() ? KeyFocus::NodeCanvas : KeyFocus::Other;
    const auto duplicateTarget =
        RouteDuplicateKey(focus, command, io.KeyShift, io.KeyAlt, io.WantTextInput);
    const bool duplicateKey =
        duplicateTarget == DuplicateTarget::Nodes && ImGui::IsKeyPressed(ImGuiKey_D, false);
    if (duplicateKey && nodesSelected)
        return Duplicate(actions, scene, graph, canvas.selectedNodes);

    const bool groupKey =
        canvasFocused && !typing && command && !io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_G, false);
    if (!groupKey || !nodesSelected)
        return;

    if (io.KeyShift)
        Ungroup(actions, scene, graph, canvas.selectedNodes);
    else
        Group(actions, scene, graph, canvas.selectedNodes);
}

void GraphEditor::DeleteRequestedItems(AppActions& actions, int scene, const model::Graph& graph)
{
    std::vector<std::string> nodes;
    std::vector<uint64_t> links;
    if (ed::BeginDelete())
    {
        // Rejected in the editor: the graph edit below removes them, or refuses with reasons.
        ed::LinkId link;
        while (ed::QueryDeletedLink(&link))
        {
            links.push_back(link.Get());
            ed::RejectDeletedItem();
        }
        ed::NodeId node;
        while (ed::QueryDeletedNode(&node))
        {
            if (auto it = m_nodeIds.find(node.Get()); it != m_nodeIds.end())
                nodes.push_back(it->second);
            ed::RejectDeletedItem();
        }
    }
    ed::EndDelete();
    if (!nodes.empty() || !links.empty())
        Delete(actions, scene, graph, nodes, links);
}

void GraphEditor::SaveMovedNodes(AppActions& actions, int scene)
{
    const auto moved = QueryMovedNodes();

    if (moved.empty())
        return;

    for (const auto& [id, position] : moved)
        m_canvas->pushed[id] = position;

    // One node let go over a lit wire is wired into it, in the same undo step as its move.
    const bool wiresIn = moved.size() == 1 && m_wireDrop && m_wireDrop->node == moved.front().first;
    const char* label = moved.size() == 1 ? "Move Node" : "Move Nodes";

    const auto move = [&](model::Graph& g) {
        for (const auto& [id, position] : moved)
        {
            if (model::Node* node = g.Find(id))
            {
                node->x = position.x;
                node->y = position.y;
            }
        }

        if (wiresIn)
            model::InsertOnWire(g, m_wireDrop->node, m_wireDrop->wire, m_wireDrop->pins);
    };

    // One undo step per drag: the editor reports a drag once it ends.
    actions.EditGraph(scene, move, wiresIn ? "Wire In Node" : label);
}

auto GraphEditor::QueryMovedNodes() const -> std::vector<std::pair<std::string, ImVec2>>
{
    std::vector<std::pair<std::string, ImVec2>> moved;

    if (!ed::BeginEdits())
        return moved;

    ed::Edit edit;

    while (ed::QueryEdit(&edit))
    {
        if (edit.Type != ed::EditType::Move)
            continue;

        for (int i = 0; i < edit.NodeCount; ++i)
        {
            const auto found = m_nodeIds.find(edit.NodesAfter[i].Id.Get());

            if (found != m_nodeIds.end())
                moved.emplace_back(found->second, edit.NodesAfter[i].Position);
        }
    }
    ed::EndEdits();
    return moved;
}

// --- Edits --------------------------------------------------------------------------------------------

void GraphEditor::Arrange(AppActions& actions, int scene, const model::Graph& graph)
{
    std::map<std::string, model::ArrangeSize> sizes;
    for (const auto& node : graph.nodes)
    {
        const ImVec2 extent = ed::GetNodeSize(NodeKey(node.id));
        if (extent.x > 0.f && extent.y > 0.f)
            sizes[node.id] = {extent.x, extent.y};
    }
    const auto positions = model::ArrangeLayered(graph, sizes);
    const bool moves = std::any_of(graph.nodes.begin(), graph.nodes.end(), [&](const model::Node& node) {
        const auto& at = positions.at(node.id);
        return at.x != node.x || at.y != node.y;
    });
    if (moves)
    {
        actions.EditGraph(
            scene,
            [&](model::Graph& g) {
                for (auto& node : g.nodes)
                {
                    if (auto it = positions.find(node.id); it != positions.end())
                    {
                        node.x = it->second.x;
                        node.y = it->second.y;
                    }
                }
            },
            "Arrange");
    }
    m_fitRequested = true; // next frame, once the nodes are at their new places
}

void GraphEditor::Duplicate(AppActions& actions, int scene, const model::Graph& graph, const std::vector<std::string>& nodes)
{
    constexpr float kOffset = 30.f; //!< Canvas units down and right of the originals, so both can be seen.
    std::vector<std::string> copyable;
    for (const auto& id : nodes)
    {
        const model::Node* node = graph.Find(id);
        if (node != nullptr && node->type != model::NodeType::Viewport)
            copyable.push_back(id);
    }
    if (copyable.empty())
        return; // only the viewport: there's one per scene
    std::vector<std::string> copies;
    auto errors = actions.EditGraph(
        scene, [&](model::Graph& g) { copies = model::DuplicateNodes(g, copyable, kOffset, kOffset); },
        copyable.size() == 1 ? "Duplicate Node" : "Duplicate Nodes");
    if (errors.empty())
        m_selectNodes = std::move(copies);
    else
        ShowErrors(std::move(errors));
}

void GraphEditor::Delete(AppActions& actions, int scene, const model::Graph& graph, const std::vector<std::string>& nodes,
                         const std::vector<uint64_t>& links)
{
    std::vector<std::string> removable;
    std::vector<model::GraphError> errors;
    for (const auto& id : nodes)
    {
        const model::Node* node = graph.Find(id);
        if (node != nullptr && node->type == model::NodeType::Viewport)
            errors.push_back({id, "The viewport can't be deleted: it's what the scene shows."});
        else if (node != nullptr)
            removable.push_back(id);
    }
    std::vector<model::Wire> wires;
    for (uint64_t key : links)
    {
        if (auto it = m_wires.find(key); it != m_wires.end())
            wires.push_back(it->second);
    }
    if (!removable.empty() || !wires.empty())
    {
        const char* label = !removable.empty() ? (removable.size() == 1 ? "Delete Node" : "Delete Nodes") : (wires.size() == 1 ? "Delete Wire" : "Delete Wires");
        auto refused = actions.EditGraph(
            scene,
            [&](model::Graph& g) {
                for (const auto& wire : wires)
                    model::Disconnect(g, wire.toNode, wire.toInput, wire.textureName);
                for (const auto& id : removable)
                    model::RemoveNode(g, id);
            },
            label);
        errors.insert(errors.end(), refused.begin(), refused.end());
    }
    if (!errors.empty())
        ShowErrors(std::move(errors));
}

} // namespace gv::app
