// Grouping on the node canvas: Group (Cmd+G) puts the selected nodes in one Group node, and Ungroup
// (Shift+Cmd+G) puts a group's nodes back (model/Groups.hpp). Each is one graph edit, so one undo step.

#include "app/GraphEditor.hpp"

#include "app/GraphHelp.hpp"
#include "app/PaneHelp.hpp"
#include "app/Shell.hpp"
#include "model/Groups.hpp"

#include <algorithm>

namespace gv::app {

namespace {

/// The groups among `nodes`.
auto GroupsAmong(const model::Graph& graph, const std::vector<std::string>& nodes)
    -> std::vector<std::string>
{
    std::vector<std::string> groups;
    for (const auto& id : nodes)
    {
        const model::Node* node = graph.Find(id);
        if (node != nullptr && node->type == model::NodeType::Group)
            groups.push_back(id);
    }
    return groups;
}

} // namespace

void GraphEditor::Group(AppActions& actions,
                        int scene,
                        const model::Graph& graph,
                        const std::vector<std::string>& nodes)
{
    const model::Node* viewport = graph.Viewport();
    const bool hasViewport = viewport != nullptr && std::ranges::count(nodes, viewport->id) > 0;
    if (hasViewport)
        return ShowErrors(
            {{viewport->id, "The viewport can't go in a group: it's what the scene shows."}});

    if (!model::CanGroup(graph, nodes))
        return;

    std::string group;
    auto errors = actions.EditGraph(
        scene, [&](model::Graph& g) { group = model::GroupNodes(g, nodes); }, "Group Nodes");

    if (!errors.empty())
        return ShowErrors(std::move(errors));

    m_selectNodes = {group};
}

void GraphEditor::Ungroup(AppActions& actions,
                          int scene,
                          const model::Graph& graph,
                          const std::vector<std::string>& nodes)
{
    const auto groups = GroupsAmong(graph, nodes);
    if (groups.empty())
        return;

    std::vector<std::string> restored;
    const auto ungroupEach = [&](model::Graph& g) {
        for (const auto& id : groups)
        {
            const auto ids = model::UngroupNode(g, id);
            restored.insert(restored.end(), ids.begin(), ids.end());
        }
    };
    auto errors =
        actions.EditGraph(scene, ungroupEach, groups.size() == 1 ? "Ungroup" : "Ungroup All");

    if (!errors.empty())
        return ShowErrors(std::move(errors));

    m_selectNodes = std::move(restored);
}

void GraphEditor::DrawGroupMenuItems(AppActions& actions,
                                     int scene,
                                     const model::Graph& graph,
                                     const model::Node& node)
{
    // The selection, if the node is in it; else the node alone.
    const auto& selected = m_canvas->selectedNodes;
    const bool inSelection = std::ranges::find(selected, node.id) != selected.end();
    const std::vector<std::string> nodes = inSelection ? selected : std::vector{node.id};

    const bool canGroup = model::CanGroup(graph, nodes);

    if (ImGui::MenuItem("Group", "Cmd+G", false, canGroup))
        Group(actions, scene, graph, nodes);

    const char* now = canGroup ? "" : "The Viewport can't go in a group.";
    ExplainItem(help::WithNow(help::kGroupNodes, now));

    const bool hasGroups = !GroupsAmong(graph, nodes).empty();

    if (!hasGroups)
        return;

    if (ImGui::MenuItem("Ungroup", "Shift+Cmd+G"))
        Ungroup(actions, scene, graph, nodes);

    ExplainItem(help::kUngroupNodes);
}

} // namespace gv::app
