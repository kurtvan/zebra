// The node canvas's popups and messages: the right-click menus (the Add menu itself is
// AddMenuPopup.hpp), a node's own popup, the tooltip of the moment, and the red list of reasons
// when an edit or a wire is refused.

#include "app/GraphEditor.hpp"

#include "app/NodeMenu.hpp"
#include "app/PaneHelp.hpp"
#include "app/SelectionEdits.hpp"
#include "app/Widgets.hpp"
#include "app/nodes/ColourPicker.hpp"

#include <imgui_node_editor.h>

#include <algorithm>
#include <cmath>

namespace ed = ax::NodeEditor;

namespace gv::app {

namespace {

constexpr float kErrorDismissDistance = 80.f; //!< The error list goes when the mouse moves this far away.

} // namespace

void GraphEditor::DrawPopups(NodeContext& context, AppActions& actions, const model::Graph& graph, int scene)
{
    ed::Suspend(); // popups and tooltips draw outside the zoomed canvas
    OpenRequestedPopups();
    DrawAddMenu(actions, graph, scene);
    DrawNodeContextMenu(context, actions, graph, scene);
    DrawNodeOptionsPopup(context, graph);
    DrawCanvasTooltip();
    ed::Resume();
}

void GraphEditor::OpenRequestedPopups()
{
    ed::NodeId contextNode;
    const bool isNodeClicked = ed::ShowNodeContextMenu(&contextNode);
    const bool isCanvasClicked = !isNodeClicked && ed::ShowBackgroundContextMenu();
    const auto clicked = m_nodeIds.find(contextNode.Get());

    if (isNodeClicked && clicked != m_nodeIds.end())
    {
        m_contextNode = clicked->second;
        ImGui::OpenPopup("node-context");
    }

    if (isCanvasClicked)
    {
        m_addAt = m_mouseCanvas;
        AddMenuPopup::Open();
    }

    if (m_openNodePopup)
        ImGui::OpenPopup("node-popup");
}

void GraphEditor::DrawNodeContextMenu(NodeContext& context,
                                      AppActions& actions,
                                      const model::Graph& graph,
                                      int scene)
{
    if (!ImGui::BeginPopup("node-context"))
        return;

    const model::Node* node = graph.Find(m_contextNode);

    if (node == nullptr)
    {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }

    const std::vector<std::string> nodes = SelectionWith(node->id);
    NodeMenu menu = NodeMenuFor(graph, *node, nodes);
    menu.isPreviewOn.reset();                                 // it's on the title bar here
    menu.canDelete = node->type != model::NodeType::Viewport; // Delete is only for this one
    menu.isDeletingSeveral = false;

    const std::optional<graphview::PickedAct> chosen = DrawNodeMenuItems(menu);
    ImGui::EndPopup();
    if (chosen)
        CarryOutNodeChoice(*chosen, context, actions, scene, graph, *node);
}

void GraphEditor::CarryOutNodeChoice(graphview::PickedAct chosen,
                                     NodeContext& context,
                                     AppActions& actions,
                                     int scene,
                                     const model::Graph& graph,
                                     const model::Node& node)
{
    const std::vector<std::string> nodes = SelectionWith(node.id);

    switch (chosen)
    {
        case graphview::PickedAct::Collapse:
        case graphview::PickedAct::Expand:
            return ToggleExpanded(context, node);
        case graphview::PickedAct::Group:
            return Group(actions, scene, graph, nodes);
        case graphview::PickedAct::Ungroup:
            return Ungroup(actions, scene, graph, nodes);
        case graphview::PickedAct::Delete:
            return Delete(actions, scene, graph, {node.id}, {});
        case graphview::PickedAct::Arrange:
        case graphview::PickedAct::Duplicate:
        case graphview::PickedAct::ShowPreview:
        case graphview::PickedAct::HidePreview:
        case graphview::PickedAct::TurnEnds:
            return; // not in this menu
    }
}

auto GraphEditor::SelectionWith(const std::string& node) const -> std::vector<std::string>
{
    const std::vector<std::string>& selected = m_canvas->selectedNodes;
    const bool isSelected = std::ranges::find(selected, node) != selected.end();
    return isSelected ? selected : std::vector{node};
}

void GraphEditor::ToggleExpanded(NodeContext& context, const model::Node& node)
{
    const bool isExpanded = !node.expanded;
    context.EditOnce(node, ExpandLabel(isExpanded, 1),
                     [isExpanded](model::Node& changed) { changed.expanded = isExpanded; });
}

void GraphEditor::DrawNodeOptionsPopup(NodeContext& context, const model::Graph& graph)
{
    const NodePopup popup("node-popup", m_popupKind, context);
    if (!popup.IsOpen())
        return;

    const model::Node* node = graph.Find(m_popupNode);
    if (node != nullptr)
        DrawNodePopup(*node, m_popupKind, context);
    else
        ImGui::CloseCurrentPopup();
}

void GraphEditor::DrawCanvasTooltip()
{
    if (!m_hoverTooltip.empty())
        ShowTip("%s", m_hoverTooltip.c_str());
    else if (!m_bodyTooltip.empty() && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId))
        ShowTip("%s", m_bodyTooltip.c_str());
}

// --- Refused edits ------------------------------------------------------------------------------------

void GraphEditor::ShowErrors(std::vector<model::GraphError> errors)
{
    m_pendingErrors = std::move(errors);
    m_errorsPending = true;
}

void GraphEditor::DrawErrors()
{
    const auto now = std::chrono::steady_clock::now();
    const ImVec2 mouse = ImGui::GetMousePos();
    if (m_errorsPending)
    {
        m_errors = ErrorNote{std::move(m_pendingErrors), mouse, now};
        m_pendingErrors.clear();
        m_errorsPending = false;
    }
    if (!m_errors)
        return;
    if (ErrorsExpired(mouse, now))
    {
        m_errors.reset();
        return;
    }
    DrawErrorList();
}

auto GraphEditor::ErrorsExpired(ImVec2 mouse, std::chrono::steady_clock::time_point now) const -> bool
{
    // Up for 3 s plus 1 s per extra error, or until the mouse moves away.
    const double seconds = std::chrono::duration<double>(now - m_errors->shown).count();
    const double lifetime = 3.0 + static_cast<double>(m_errors->errors.size() > 0 ? m_errors->errors.size() - 1 : 0);
    const float dx = mouse.x - m_errors->position.x;
    const float dy = mouse.y - m_errors->position.y;
    return seconds > lifetime || std::sqrt(dx * dx + dy * dy) > kErrorDismissDistance;
}

void GraphEditor::DrawErrorList()
{
    ImGui::SetNextWindowPos(ImVec2(m_errors->position.x + 14.f, m_errors->position.y + 14.f));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, CurrentTheme().errorPopup);
    ImGui::Begin("##graph-errors", nullptr,
                 ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing);
    for (const auto& error : m_errors->errors)
        ImGui::TextColored(kRed, "%s", error.message.c_str());
    ImGui::End();
    ImGui::PopStyleColor();
}

} // namespace gv::app
