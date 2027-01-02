#pragma once

// Describes the scene being edited as blocks for the 3D node graph to draw
// (graphview/SceneBlocks.hpp): what today's canvas shows on its nodes, and what's in its groups.

#include "app/nodes/NodeUi.hpp"
#include "graphview/SceneBlocks.hpp"

#include <functional>
#include <string>
#include <vector>

namespace gv::app {

/// The screens on blocks, and the controls.
struct BlockScreens {
    bool areOn{false};              //!< Off: no block has one.
    float pictureShape{16.f / 9.f}; //!< The scene's pictures', width over height.
    /// Rows leave room for the controls that Graph3DControls draws. Dear ImGui measures them, so
    /// this only works inside one of its windows.
    bool leaveRoomForControls{false};
    bool hideSliders{false}; //!< But not on those whose own button was pressed.
    /// What a display plots (graphview::Node::samples) for the node with this id, as the engine
    /// plays it. Empty: displays stay empty.
    std::function<std::vector<float>(const std::string& node)> heightsOf{};
};

/// graphview::Node::picture of an output that isn't the one `node` itself shows: a group's pin can
/// stand for it (Cells has four). Otherwise it's the node's id, as the engine plays it.
inline auto PictureOfOutput(const std::string& node, int output) -> std::string
{
    return node + " output " + std::to_string(output);
}

/// The scene of `app` now, with every setting where its wire has it this frame. It changes nothing.
/// A block has a screen if its node shows a picture or a field, whether that's ready or not, or
/// has a display (graphview/Displays.hpp).
/// Cheap enough to call every frame: test_scene_blocks.cpp has a measurement to run by hand.
auto ReadSceneBlocks(NodeContext& app, const BlockScreens& screens = {}) -> graphview::SceneBlocks;

} // namespace gv::app
