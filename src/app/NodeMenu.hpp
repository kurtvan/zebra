#pragma once

// A node's right-click menu: what's in it and what it says. Both graphs draw it with this: the 2D
// one in GraphEditorPopups.cpp, the 3D one in Graph3DMenus.cpp. Each does what's chosen itself.

#include "graphview/Wishes.hpp"
#include "model/Graph.hpp"

#include <optional>
#include <string>
#include <vector>

namespace gv::app {

struct NodeMenu {
    const char* kind{""};              //!< Of the node that was clicked, at the top.
    bool isExpanded{true};             //!< It is, so the item says Collapse.
    std::optional<bool> isPreviewOn{}; //!< Nullopt: there's no switch for it here.
    bool canGroup{false};
    bool hasGroups{false}; //!< So there's something to ungroup.
    bool canArrange{false}; //!< Several are selected, in a graph that arranges only those.
    bool canDelete{false};
    bool isDeletingSeveral{false};
};

/// The menu for `clicked`, where what's chosen is for all of `nodes` (it's one of them).
auto NodeMenuFor(const model::Graph& level,
                 const model::Node& clicked,
                 const std::vector<std::string>& nodes) -> NodeMenu;

/// Draws it in the open popup. Returns what was chosen.
auto DrawNodeMenuItems(const NodeMenu& menu) -> std::optional<graphview::PickedAct>;

} // namespace gv::app
