#pragma once

// The field maths nodes: one node type, FieldMath, does each operation (FieldMathParams::op), as the Math node
// does for numbers. Its maths is compiled to a shader (field/FieldCompiler.hpp), not worked out here.

#include "model/Graph.hpp"

namespace gv::model {

/// "Add": the node's name for `op`, its title on the canvas and in the Add menu.
auto FieldOpName(FieldOp op) -> const char*;
/// How many field inputs a node of `op` has: a and b (Mix also by), or one input.
auto FieldInputCount(FieldOp op) -> int;
/// A new node of `op`, changing nothing: Multiply's numbers at 1, Remap from 0..1 onto 0..1.
auto FieldMathDefaults(FieldOp op) -> FieldMathParams;

} // namespace gv::model
