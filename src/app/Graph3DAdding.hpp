#pragma once

// Adding nodes in the 3D graph: the Add menu the 2D graph has too, where the ground was
// right-clicked, also in groups, and where there's room for what's added. Graph3DPane has one.

#include "app/AddMenuPopup.hpp"
#include "app/ReadSceneBlocks.hpp"
#include "app/nodes/NodeUi.hpp"
#include "graphview/Hands.hpp"

#include <functional>
#include <optional>
#include <string>

namespace gv::app {

/// Adds to a level of the show, at this place. Returns the id of the node it's about, or "".
using AddToLevel = std::function<std::string(model::Graph& level, graphview::CanvasPlace at)>;

/// Does `add` to the scene of `app` as one undo step, on the level of `ground` and as near to it as
/// there's room for all that's added. Returns what it's about: nullopt if nothing was added, and
/// then the app has said why.
auto AddOnGround(const graphview::GroundPlace& ground,
                 const AddToLevel& add,
                 const char* label,
                 NodeContext& app,
                 const BlockScreens& screens) -> std::optional<graphview::NodeName>;

/// What an empty scene says. Null: it isn't empty.
auto HowToBegin(const model::Graph& scene) -> const char*;

class Graph3DAdding
{
public:
    /// Opens the menu if `hands` clicked the ground of `scene`, draws it while it's open, and adds
    /// what's picked in it. Returns the new node.
    auto Draw(graphview::Hands& hands,
              const std::string& scene,
              NodeContext& app,
              const BlockScreens& screens) -> std::optional<graphview::NodeName>;

private:
    AddMenuPopup m_menu;
    std::string m_scene{}; //!< The menu's: where its node goes.
    graphview::GroundPlace m_ground{};
};

} // namespace gv::app
