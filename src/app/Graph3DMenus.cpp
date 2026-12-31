// The 3D graph's menus of a node and of a wire. See Graph3DMenus.hpp.

#include "app/Graph3DMenus.hpp"

#include "app/GraphHelp.hpp"
#include "app/Help.hpp"
#include "app/NodeMenu.hpp"
#include "model/Groups.hpp"

#include <algorithm>
#include <optional>
#include <vector>

namespace gv::app {

using graphview::PickedAct;
using graphview::PickedWish;

namespace {

constexpr const char* kPopup = "3d-graph-menu";

/// Whether what was clicked is still part of what's picked. It isn't if it's gone.
auto IsStillPicked(const PickedWish& picked, const graphview::MenuClick& click) -> bool
{
    if (click.node)
        return std::ranges::find(picked.nodes, *click.node) != picked.nodes.end();

    return std::ranges::find(picked.wires, *click.wire) != picked.wires.end();
}

auto DrawNodeMenuFor(const graphview::NodeName& clicked, const PickedWish& picked, NodeContext& app)
    -> std::optional<PickedAct>
{
    const model::Graph* level = model::GraphInside(app.SceneGraph(), clicked.path);
    const model::Node* node = level != nullptr ? level->Find(clicked.node) : nullptr;
    if (node == nullptr)
        return std::nullopt;

    std::vector<std::string> ids; // without a group's own pins, which nothing here is for
    for (const graphview::NodeName& name : picked.nodes)
    {
        if (level->Find(name.node) != nullptr)
            ids.push_back(name.node);
    }

    NodeMenu menu = NodeMenuFor(*level, *node, ids);
    menu.canArrange = ids.size() > 1;
    return DrawNodeMenuItems(menu);
}

auto DrawWireMenu() -> std::optional<PickedAct>
{
    const bool isChosen = ImGui::MenuItem("Remove");
    ExplainItem(help::kRemoveWire);
    return isChosen ? std::optional(PickedAct::Delete) : std::nullopt;
}

} // namespace

void Graph3DMenus::Draw(graphview::Hands& hands, const std::string& scene, NodeContext& app)
{
    if (std::optional<graphview::MenuClick> click = hands.TakeMenuClick())
    {
        m_click = std::move(*click);
        m_scene = scene;
        ImGui::OpenPopup(kPopup);
    }

    if (!ImGui::BeginPopup(kPopup))
        return;

    // An undo, or another scene chosen by a cue or a controller, can take away what it's for.
    const std::optional<PickedWish> picked = hands.PickedHere();
    const bool isGone = scene != m_scene || !picked || !IsStillPicked(*picked, m_click);
    if (isGone)
    {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }

    const std::optional<PickedAct> chosen =
        m_click.node ? DrawNodeMenuFor(*m_click.node, *picked, app) : DrawWireMenu();
    if (chosen)
        hands.AskForPicked(*chosen);

    ImGui::EndPopup();
}

} // namespace gv::app
