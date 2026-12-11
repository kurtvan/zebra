#pragma once

// The field space node: one node type, FieldSpace, does each space operation
// (FieldSpaceParams::op): it
// looks its input field up at a moved position. Its maths is compiled to a shader
// (field/FieldSpace.hpp).

#include "model/Graph.hpp"

namespace gv::model {

/// "Move": the node's name for `op`, its title on the canvas and in the Add menu.
auto SpaceOpName(SpaceOp op) -> const char*;
/// How many field inputs a node of `op` has: the field to move, and (Offset) three fields to push
/// by.
auto SpaceFieldInputCount(SpaceOp op) -> int;
/// A new node of `op`, changing nothing: Scale at 1, Repeat's period at 1.
auto FieldSpaceDefaults(SpaceOp op) -> FieldSpaceParams;

} // namespace gv::model
