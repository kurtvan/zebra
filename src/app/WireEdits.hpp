#pragma once

// What dragging a wire does to a graph, what it's called for undo, and why it can't be done. Both
// graphs do it with this: the 2D one in GraphEditorCreate.cpp, the 3D one in Graph3DWires.cpp.
// Pure.

#include "model/Graph.hpp"

#include <functional>
#include <string>
#include <vector>

namespace gv::app {

/// A pin, as a wire has it.
struct WireEnd {
    std::string node;
    bool isOutput{false};
    int index{0};        //!< Which of the node's inputs, or of its outputs.
    std::string texture; //!< Into a preset's texture input: the texture.
};

struct WireEdit {
    const char* label{""}; //!< The undo step's.
    /// False: one of the nodes isn't in the graph.
    std::function<bool(model::Graph&)> change;
    std::vector<model::GraphError> refused{}; //!< Why it can't be, whatever the graph. Mostly none.
};

/// Wires two pins, whichever was first.
auto ConnectPins(const WireEnd& one, const WireEnd& other) -> WireEdit;
/// Takes `wire` out of its input and puts it in `to`.
auto MoveWire(const model::Wire& wire, const WireEnd& to) -> WireEdit;
auto DisconnectWire(const model::Wire& wire) -> WireEdit;

inline constexpr const char* kLetGoToDisconnect = "Let go to disconnect.";

/// Why `graph` won't have `edit`, in words for the artist. Empty: it will.
auto WhyNot(const WireEdit& edit, const model::Graph& graph) -> std::vector<model::GraphError>;

/// The errors' messages, one per line.
auto JoinErrorMessages(const std::vector<model::GraphError>& errors) -> std::string;

} // namespace gv::app
