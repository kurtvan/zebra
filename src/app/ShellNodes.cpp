// The Nodes pane: the selected scene's nodes as a filterable table, dimmed when they don't reach the viewport.
// Clicking a row selects that node on the Graph and centres the canvas on it.

#include "app/Shell.hpp"

#include "app/Help.hpp"
#include "app/PaneHelp.hpp"
#include "app/ShellPanels.hpp"
#include "app/Widgets.hpp"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>

namespace gv::app {

void Shell::DrawNodes(ShellState& state, AppActions& actions)
{
    DockWithLibraryOnFirstUse(kNodes); // layouts saved before this panel existed don't place it
    const bool onScreen = ImGui::Begin(kNodes);
    ExplainPane(help::kNodesPane);

    if (!onScreen)
    {
        ImGui::End();
        return;
    }
    const auto& performance = state.document->Get();
    const int index = *state.selectedScene;
    if (index < 0 || index >= static_cast<int>(performance.scenes.size()))
    {
        ImGui::TextColored(kDim, "Select a scene to see its nodes.");
        ImGui::End();
        return;
    }
    const model::Scene& scene = performance.scenes[static_cast<size_t>(index)];
    const auto rows = model::ListNodes(scene.graph, m_nodeFilter,
                                       [&](const model::Node& node) { return m_graph.TitleOf(state, actions, index, node); });

    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x, 260.f));
    ImGui::InputTextWithHint("##node-filter", "Filter by name or type", &m_nodeFilter);
    ExplainItemWithOption(help::kNodeFilter);
    ImGui::SameLine();
    ImGui::TextColored(kDim, "%zu of %zu nodes in \"%s\"", rows.size(), scene.graph.nodes.size(), scene.DisplayName().c_str());
    ExplainItemWithOption(help::kNodeCount);
    DrawNodeTable(rows, scene);
    ImGui::End();
}

void Shell::DrawNodeTable(const std::vector<model::NodeRow>& rows, const model::Scene& scene)
{
    const std::string selected = m_graph.SelectedNode(scene.id);
    if (!ImGui::BeginTable("nodes", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp))
        return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 3.f);
    ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthStretch, 1.5f);
    ImGui::TableSetupColumn("Viewport", ImGuiTableColumnFlags_WidthFixed);
    DrawTableHeaders({help::kNodeNameColumn, help::kNodeTypeColumn, help::kViewportColumn});
    for (const auto& row : rows)
    {
        ImGui::PushID(row.id.c_str());
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (!row.connected)
            ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        if (ImGui::Selectable(row.label.c_str(), row.id == selected, ImGuiSelectableFlags_SpanAllColumns))
            m_graph.FocusNode(scene.id, row.id);

        ExplainItem(
            {.name = row.label,
             .what = row.connected ? "Reaches the viewport." : "Doesn't reach the viewport.",
             .next = "Click to find it on the canvas."});

        ImGui::TableNextColumn();
        ImGui::TextUnformatted(row.type.c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(row.connected ? "Yes" : "No");
        if (!row.connected)
            ImGui::PopStyleColor();
        ImGui::PopID();
    }
    ImGui::EndTable();
}

} // namespace gv::app
