// The node canvas's popups and messages: the right-click menus (the Add menu itself is
// AddMenuPopup.hpp), a node's own popup, the tooltip of the moment, and the red list of reasons
// when an edit or a wire is refused.

#include "app/GraphEditor.hpp"

#include "app/GraphHelp.hpp"
#include "app/Help.hpp"
#include "app/PaneHelp.hpp"
#include "app/Widgets.hpp"

#include <imgui_node_editor.h>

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

    ImGui::TextColored(kDim, "%s", model::DisplayName(node->type));
    DrawCollapseMenuItem(context, *node);
    DrawGroupMenuItems(actions, scene, graph, *node);
    DrawDeleteMenuItem(actions, scene, graph, *node);
    ImGui::EndPopup();
}

void GraphEditor::DrawCollapseMenuItem(NodeContext& context, const model::Node& node)
{
    const bool expanded = node.expanded;
    const char* undo = expanded ? "Collapse Node" : "Expand Node";
    const bool chosen = ImGui::MenuItem(expanded ? "Collapse" : "Expand");
    ExplainItem(expanded ? help::kCollapseNode : help::kExpandNode);

    if (chosen)
        context.EditOnce(node, undo, [](model::Node& n) { n.expanded = !n.expanded; });
}

void GraphEditor::DrawDeleteMenuItem(AppActions& actions,
                                     int scene,
                                     const model::Graph& graph,
                                     const model::Node& node)
{
    const bool deletable = node.type != model::NodeType::Viewport;
    const bool chosen = ImGui::MenuItem("Delete", nullptr, false, deletable);

    const char* now =
        deletable ? "" : "The Viewport stays: a scene can't show anything without it.";
    ExplainItem(help::WithNow(help::kDeleteNode, now));

    if (chosen)
        Delete(actions, scene, graph, {node.id}, {});
}

void GraphEditor::DrawNodeOptionsPopup(NodeContext& context, const model::Graph& graph)
{
    if (!ImGui::BeginPopup("node-popup"))
        return;
    if (const model::Node* node = graph.Find(m_popupNode))
        DrawNodePopup(*node, m_popupKind, context);
    else
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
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
