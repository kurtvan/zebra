#pragma once

// What moving nodes does to a graph, and its undo step's name, for both graphs: the 2D one in
// GraphEditorActions.cpp, the 3D one in Graph3DEdits.cpp. Pure.

#include "model/Graph.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace gv::app {

struct MovedNode {
    std::string id{};
    float x{0.f}, y{0.f}; //!< Where to: model::Node's own, on the canvas.
};

/// One that isn't in the graph any more is left out.
void MoveNodes(model::Graph& graph, const std::vector<MovedNode>& moved);
auto MoveLabel(std::size_t count) -> const char*;

} // namespace gv::app
