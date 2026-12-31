#pragma once

// What files dropped on the graph do to it, and what that's called for undo, for both graphs: the
// 2D one in GraphEditorCreate.cpp, the 3D one in Graph3DDropping.cpp. Which node a file makes is
// library::AddMediaNode. Pure.

#include "model/Graph.hpp"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace gv::app {

/// Adds a node for each of `files` that makes one, the first at this place on the canvas and the
/// others in a column from there. Returns their ids.
auto AddDroppedFiles(model::Graph& graph,
                     const std::vector<std::filesystem::path>& files,
                     float x,
                     float y) -> std::vector<std::string>;
auto DropLabel(std::size_t count) -> const char*;

/// What it's called when a node of this type is given another file: "Change Video".
auto ChangeFileLabel(model::NodeType type) -> std::string;

} // namespace gv::app
