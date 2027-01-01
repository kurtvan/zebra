#pragma once

// Dropping a node onto a wire: which input and output of the node would take the wire's place in the
// path, and the edit that puts it there. Pure; the canvas's part is app/GraphEditorInsert.cpp.

#include "model/Graph.hpp"

#include <optional>
#include <span>
#include <string>

namespace gv::model {

/// The pins of a node put in between a wire's two ends.
struct Insertion {
    int input{0};  //!< Takes what the wire carried.
    int output{0}; //!< Goes on to where the wire went.

    auto operator==(const Insertion&) const -> bool = default;
};

/// Whether node `id` could be dropped onto some wire: it has an input and an output with no wire.
auto CanTakeWire(const Graph& graph, const std::string& id) -> bool;

/// How node `id` goes in between `wire`'s ends: the first input and output that fit, by the rules for
/// wiring by hand, a node's main inputs before its settings'. Nullopt if none fit, or if the ones that
/// fit already have a wire (moving a wired node never rewires anything).
auto FindInsertion(const Graph& graph, const std::string& id, const Wire& wire)
    -> std::optional<Insertion>;

/// The same for a node in a group of `scene`, or in one inside that. `path` is the groups,
/// outermost first. Empty: the scene's own.
auto FindInsertion(const Graph& scene,
                   std::span<const std::string> path,
                   const std::string& id,
                   const Wire& wire) -> std::optional<Insertion>;

/// Replaces `wire` with source -> node `id` -> destination. The destination's setting and every other
/// wire are kept. Does nothing if `wire` isn't in the graph.
void InsertOnWire(Graph& graph, const std::string& id, const Wire& wire, const Insertion& pins);

} // namespace gv::model
