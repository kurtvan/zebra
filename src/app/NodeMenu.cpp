// A node's right-click menu, for both graphs. See NodeMenu.hpp.

#include "app/NodeMenu.hpp"

#include "app/GraphHelp.hpp"
#include "app/PaneHelp.hpp"
#include "app/SelectionEdits.hpp"
#include "app/Widgets.hpp"
#include "model/Groups.hpp"

namespace gv::app {

namespace {

using graphview::PickedAct;

/// Whether the preview of `clicked` is on, or if it has none, that of the first that has one.
auto PreviewSwitchOf(const model::Graph& level,
                     const model::Node& clicked,
                     const std::vector<std::string>& nodes) -> std::optional<bool>
{
    if (HasScreenPreview(clicked))
        return clicked.preview;

    for (const std::string& id : nodes)
    {
        const model::Node* node = level.Find(id);
        if (node != nullptr && HasScreenPreview(*node))
            return node->preview;
    }
    return std::nullopt;
}

/// One item, with what it says when it's pointed at.
auto Item(const char* words, const HelpText& help, const char* keys = nullptr) -> bool
{
    const bool isChosen = ImGui::MenuItem(words, keys);
    ExplainItem(help);
    return isChosen;
}

auto DrawViewItems(const NodeMenu& menu) -> std::optional<PickedAct>
{
    std::optional<PickedAct> chosen;
    const bool isExpanded = menu.isExpanded;
    if (Item(isExpanded ? "Collapse" : "Expand",
             isExpanded ? help::kCollapseNode : help::kExpandNode))
        chosen = isExpanded ? PickedAct::Collapse : PickedAct::Expand;

    if (!menu.isPreviewOn)
        return chosen;

    const bool isOn = *menu.isPreviewOn;
    if (Item(isOn ? "Hide Preview" : "Show Preview",
             isOn ? help::kHidePreview : help::kShowPreview))
        chosen = isOn ? PickedAct::HidePreview : PickedAct::ShowPreview;

    return chosen;
}

auto DrawGroupItems(const NodeMenu& menu) -> std::optional<PickedAct>
{
    std::optional<PickedAct> chosen;
    if (ImGui::MenuItem("Group", "Cmd+G", false, menu.canGroup))
        chosen = PickedAct::Group;

    const char* now = menu.canGroup ? "" : "The Viewport can't go in a group.";
    ExplainItem(help::WithNow(help::kGroupNodes, now));

    if (menu.hasGroups && Item("Ungroup", help::kUngroupNodes, "Shift+Cmd+G"))
        chosen = PickedAct::Ungroup;
    if (menu.canArrange && Item("Arrange", help::kArrangeSelected))
        chosen = PickedAct::Arrange;

    return chosen;
}

auto DrawDeleteItem(const NodeMenu& menu) -> bool
{
    const bool isChosen = ImGui::MenuItem("Delete", nullptr, false, menu.canDelete);
    const HelpText& help = menu.isDeletingSeveral ? help::kDeleteSelected : help::kDeleteNode;
    const char* now =
        menu.canDelete ? "" : "The Viewport stays: a scene can't show anything without it.";
    ExplainItem(help::WithNow(help, now));
    return isChosen;
}

} // namespace

auto NodeMenuFor(const model::Graph& level,
                 const model::Node& clicked,
                 const std::vector<std::string>& nodes) -> NodeMenu
{
    return {.kind = model::DisplayName(clicked.type),
            .isExpanded = clicked.expanded,
            .isPreviewOn = PreviewSwitchOf(level, clicked, nodes),
            .canGroup = model::CanGroup(level, nodes),
            .hasGroups = !GroupsAmong(level, nodes).empty(),
            .canDelete = !CopyableAmong(level, nodes).empty(), // all but the Viewport
            .isDeletingSeveral = nodes.size() > 1};
}

auto DrawNodeMenuItems(const NodeMenu& menu) -> std::optional<PickedAct>
{
    ImGui::TextColored(kDim, "%s", menu.kind);
    std::optional<PickedAct> chosen = DrawViewItems(menu);

    const std::optional<PickedAct> grouping = DrawGroupItems(menu);
    if (grouping)
        chosen = grouping;
    if (DrawDeleteItem(menu))
        chosen = PickedAct::Delete;

    return chosen;
}

} // namespace gv::app
