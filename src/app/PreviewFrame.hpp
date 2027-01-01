#pragma once

// What every kind of node preview is planned from (NodePreviews, ObjectPreviews, SignalPreviews,
// ChainPreviews): one frame of the graph on the screen, and what its nodes' numbers are.

#include "model/Graph.hpp"
#include "model/nodes/NodeDef.hpp"

#include <map>
#include <set>
#include <string>

namespace gv::thumbnails {
class PreviewRenderer;
}

namespace gv::engine {
class Engine;
}

namespace gv::app {

/// Nodes that previews in sight need something of from the live show; true: also the one under the
/// pointer.
using NeededNodes = std::map<std::string, bool>;

/// What the previews need from one canvas frame.
struct PreviewFrame {
    thumbnails::PreviewRenderer* renderer{nullptr};
    const model::Graph* graph{nullptr};
    std::string sceneId;
    const engine::Engine* engine{
        nullptr};  //!< What plays the show, for what only it has. May be null.
    int scene{-1}; //!< The scene's index in it.
    model::SignalValues signals;
    model::SignalValues levels; //!< Audio In and Band nodes' levels (SignalInputs::levels).
    std::string hovered;        //!< The node under the pointer, or "".
    bool on{true};              //!< The canvas toolbar's Previews switch.
    double now{0.0};            //!< Seconds, on a steady clock.
    /// The only nodes to preview, by id: the 3D graph's that can be seen. Null: all of them.
    const std::set<std::string>* inSight{nullptr};

    [[nodiscard]] auto CanSee(const std::string& node) const -> bool
    {
        return inSight == nullptr || inSight->contains(node);
    }
};

} // namespace gv::app
