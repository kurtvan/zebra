#pragma once

// A number typed for a slider of the 3D graph: the same text box a click on a 2D graph's slider
// opens (nodes/ValueSlider.hpp), laid over the slider. Graph3DPane has one.

#include "app/nodes/NodeUi.hpp"
#include "graphview/Hands.hpp"

#include <optional>

namespace gv::app {

class Graph3DTyping
{
public:
    /// Draws the box for the slider that `hands` say was clicked, if one was. `origin` is the
    /// pane's top left, and `height` how tall it is. Returns whether a number was set.
    auto Draw(graphview::Hands& hands, NodeContext& app, ImVec2 origin, float height) -> bool;

private:
    std::optional<graphview::SliderName> m_open{}; //!< The slider whose box is on the screen.
};

} // namespace gv::app
