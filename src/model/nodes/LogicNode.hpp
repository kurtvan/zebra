#pragma once

// The logic nodes' rules, shared by the node and its tests. One node type, Logic, does all five operations
// (LogicParams::op): And, Or and Not of on/off inputs, and Toggle and Counter, which count rises of theirs.

#include "model/Graph.hpp"

#include <optional>

namespace gv::model {

/// "AND": the node's name for `op`, its title on the canvas and in the Add menu.
auto LogicOpName(LogicOp op) -> const char*;
/// How many inputs a node of `op` has when `lastWired` is its last wired input (-1: none). And and Or have
/// one empty input after it (at least 2, at most kMaxLogicInputs); the others 1.
auto LogicInputCount(LogicOp op, int lastWired) -> int;
/// A new node of `op`: And's inputs on and Or's off, so an empty one changes nothing.
auto LogicDefaults(LogicOp op) -> LogicParams;

/// The node's output this frame, exactly 0 or 1 (a Counter's: its step / (count - 1)), from its inputs'
/// values (a wired input's is its wire's: ModulatedNode) and its own output last frame (`last`; none yet:
/// off, step 0). An input is on from 0.5. A Toggle's and a Counter's input is 1 only on the frame its wire
/// rises, so the Toggle flips and the Counter steps then, wrapping to 0 after its last step.
auto LogicOutput(const LogicParams& params, std::optional<float> last) -> float;

} // namespace gv::model
