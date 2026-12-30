#pragma once

// The 3D graph (src/graphview/) in the Graph pane, in today's graph's place while View > 3D Graph
// is on: reads the scene afresh every frame, and shows the picture that a GraphArtist draws. Only
// for looking: it never changes the show. GraphEditor has one.

#include "app/nodes/NodeUi.hpp"
#include "graphview/Graph.hpp"
#include "graphview/View.hpp"

#include <imgui.h>

namespace gv::app {

/// A frame of the 3D graph to draw.
struct GraphToDraw {
    const graphview::Graph& graph;
    const graphview::View& view;
    int width{0}, height{0}; //!< In the screen's pixels.
    float sharpness{1.0f};   //!< The screen's pixels in a point.
    int bigPixel{2};         //!< How many of them the graph's own pixels are, each way.
    double seconds{0.0};
};

/// Draws the 3D graph for the pane, which never uses OpenGL itself. The App's is AppGraphArtist.
class GraphArtist
{
public:
    virtual ~GraphArtist() = default;

    /// Whether it can be drawn on this Mac. The first time, this gets everything ready.
    virtual auto CanDraw() -> bool = 0;
    /// Returns a texture with its bottom row first, good until the next call.
    virtual auto DrawGraph(const GraphToDraw& wanted) -> unsigned int = 0;
};

/// Where the graph goes on the screen.
struct Graph3DPlace {
    ImVec2 origin{0, 0}; //!< Its top left.
    ImVec2 size{0, 0};
};

class Graph3DPane
{
public:
    /// Draws the whole scene of `context` in the current window. Returns whether the 2D graph was
    /// asked for instead.
    [[nodiscard]] auto Draw(NodeContext& context, GraphArtist& artist, const Graph3DPlace& place)
        -> bool;

private:
    graphview::View m_view{};
};

} // namespace gv::app
