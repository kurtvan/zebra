#pragma once

// The labels on selected wires in the 3D graph, which say what the wires carry, and from where to
// where. They only show: a click goes to the graph under them. With no wire selected they do
// nothing at all. Graph3DPane has one.

#include "app/Graph3DControls.hpp"
#include "app/WireLabels.hpp"
#include "graphview/Hands.hpp"

#include <string>
#include <vector>

namespace gv::app {

class Graph3DWireLabels
{
public:
    /// Works out what the labels of this frame say, and where they go. None while the hand has a
    /// box or a wire.
    void Plan(graphview::Hands& hands, const graphview::Graph& graph, const Graph3DArea& pane);
    /// Where they are, from the pane's bottom left.
    [[nodiscard]] auto Boxes() const -> std::vector<graphview::Rect>;
    /// Over the graph, and over its controls.
    void Draw() const;

private:
    struct Shown {
        std::vector<std::string> lines;
        graphview::Carries carries;
        graphview::Rect box{};
    };

    void Place(const graphview::WireWays& ways, const graphview::Graph& graph, int level);
    void DrawLabel(const Shown& shown) const;

    std::vector<Shown> m_shown;
    Graph3DArea m_pane;
};

} // namespace gv::app
