#pragma once

// What's said at the pointer while a node is carried over a wire that it would be wired into. For
// both graphs: the 2D one says it in GraphEditorInsert.cpp, the 3D one in Graph3DWireDrops.cpp.

#include "app/nodes/NodeUi.hpp"
#include "model/WireInsert.hpp"

#include <string>

namespace gv::app {

/// `isNew`: it isn't in the scene yet, but comes from the Library.
auto WordsForWiringIn(const model::Node& node,
                      const model::Insertion& pins,
                      NodeContext& context,
                      bool isNew) -> std::string;

} // namespace gv::app
