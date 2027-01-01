#pragma once

// The 3D graph's right-click menus of a node and of a wire. What's chosen is asked of the hands, as
// the keys ask it, and Graph3DSelection does it. The ground's menu is Graph3DAdding's. Graph3DPane
// has one.

#include "app/nodes/NodeUi.hpp"
#include "graphview/Hands.hpp"

#include <string>

namespace gv::app {

class Graph3DMenus
{
public:
    /// Opens a menu if `hands` right-clicked a node or wire of `scene`, and draws it while it's
    /// open.
    void Draw(graphview::Hands& hands, const std::string& scene, NodeContext& app);

private:
    graphview::MenuClick m_click{}; //!< What the open one is for,
    std::string m_scene{};          //!< and in which scene.
};

} // namespace gv::app
