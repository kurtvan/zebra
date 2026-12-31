// Grouping on the node canvas: Group (Cmd+G) puts the selected nodes in one Group node, and Ungroup
// (Shift+Cmd+G) puts a group's nodes back (model/Groups.hpp). Each is one graph edit, so one undo step.

#include "app/GraphEditor.hpp"

#include "app/GraphHelp.hpp"
#include "app/PaneHelp.hpp"
#include "app/SelectionEdits.hpp"
#include "app/Shell.hpp"
#include "model/Groups.hpp"

#include <algorithm>

namespace gv::app {

void GraphEditor::Group(AppActions& actions,
                        int scene,
                        const model::Graph& graph,
                        const std::vector<std::string>& nodes)
{
    std::vector<model::GraphError> refused = WhyNotGrouped(graph, nodes);
    if (!refused.empty())
        return ShowErrors(std::move(refused));

    if (!model::CanGroup(graph, nodes))
        return;

    std::string group;
    auto errors = actions.EditGraph(
        scene, [&](model::Graph& g) { group = model::GroupNodes(g, nodes); }, kGroupLabel);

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
    const auto ungroup = [&](model::Graph& g) { restored = UngroupEach(g, groups); };
    auto errors = actions.EditGraph(scene, ungroup, UngroupLabel(groups.size()));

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
