#pragma once

// Which pins there are, which can be wired together, and changing the wires, with undo. Pure.

#include "graphview/Graph.hpp"

#include <optional>
#include <string>
#include <vector>

namespace gv::graphview {

struct Pin {
    int node{-1};
    int row{-1}; //!< -1: the node's own output.
    bool isInput{false};

    auto operator==(const Pin&) const -> bool = default;
};

/// Every pin of the level's node at this place.
auto PinsOf(const Level& level, int node) -> std::vector<Pin>;
/// What it takes or gives.
auto CarriedBy(const Level& level, const Pin& pin) -> Carries;
/// What's written beside it.
auto NameOf(const Level& level, const Pin& pin) -> std::string;
/// The place in Level::wires of the wire into an input, or -1.
auto WireInto(const Level& level, const Pin& input) -> int;

/// Whether a wire goes in or out there. The one at place `without` doesn't count.
auto HasWire(const Level& level, const Pin& pin, int without) -> bool;
/// `node` and all those it feeds (`isDownstream`), or that feed it, through however many others.
/// The wire at place `without` doesn't count.
auto NodesAlong(const Level& level, int node, bool isDownstream, int without) -> std::vector<bool>;
/// Wires an input and an output, in place of what the input had.
void Connect(Level& level, const Pin& one, const Pin& other);
void Unplug(Level& level, int wire);

/// Gives sliders with a Number wire their amount, takes it from the rest, and makes nodes as
/// tall as that needs. Their tops stay where they are.
void FitToWires(Level& level);

/// Undo and redo for the wires alone: sliders and nodes moved since stay where they are.
class WiringHistory
{
public:
    /// Call before a change.
    void Keep(const Graph& graph);
    void Undo(Graph& graph);
    void Redo(Graph& graph);

private:
    using Wiring = std::vector<std::vector<Wire>>; //!< Each level's.

    static auto WiringOf(const Graph& graph) -> Wiring;
    static void StepTo(Graph& graph, std::vector<Wiring>& from, std::vector<Wiring>& to);

    std::vector<Wiring> m_before{}, m_after{};
};

} // namespace gv::graphview
