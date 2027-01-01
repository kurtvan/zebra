#pragma once

// What deleting does to a graph, what it's called for undo, and what can't be deleted. Both graphs
// do it with this: the 2D one in GraphEditorActions.cpp, the 3D one in Graph3DSelection.cpp. Pure.

#include "model/Graph.hpp"

#include <string>
#include <vector>

namespace gv::app {

struct Deletion {
    std::vector<std::string> nodes{};
    std::vector<model::Wire> wires{}; //!< Beside the nodes' own, which go with them.

    auto IsEmpty() const -> bool
    {
        return nodes.empty() && wires.empty();
    }
};

inline constexpr const char* kDeleteWireLabel = "Delete Wire";

/// The undo step's.
auto DeleteLabel(const Deletion& deletion) -> const char*;

/// Takes the nodes out of `wanted` that aren't in `graph`, and those that can't be deleted. Returns
/// why not, in words for the artist.
auto LeaveOutWhatStays(const model::Graph& graph, Deletion& wanted)
    -> std::vector<model::GraphError>;

void DeleteFrom(model::Graph& graph, const Deletion& deletion);

} // namespace gv::app
