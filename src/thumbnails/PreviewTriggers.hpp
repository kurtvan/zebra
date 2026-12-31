#pragma once

// What makes a node preview stale after an edit: the part of the graph it shows (the node and
// everything wired into it, upstream). An edit elsewhere leaves it alone. Pure, so it can be tested
// without GL.

#include "model/Graph.hpp"
#include "model/nodes/NodeDef.hpp"

#include <set>
#include <string>
#include <vector>

namespace gv::thumbnails {

/// Whether `node` shows a field on the canvas: every node with a Field output does.
auto HasPreview(const model::Node& node) -> bool;
/// Whether `node` shows its picture at its point in the scene's chain: every node with a picture
/// output does, and the Viewport.
auto HasPicturePreview(const model::Node& node) -> bool;
/// The output HasPicturePreview shows, or -1 for none (the Viewport has no outputs).
auto PicturedOutput(const model::Node& node) -> int;
/// Whether `node` shows its 3D objects on their own (ObjectPreview.hpp): every node that makes or
/// hands on some does, unless it shows a field or a picture. Particles don't yet: their dots are
/// the live lane's.
auto HasObjectPreview(const model::Node& node) -> bool;
/// The output HasObjectPreview shows, or -1 for none.
auto ObjectOutput(const model::Node& node) -> int;
/// The output `node`'s preview shows: its first Field output, or -1 for none.
auto PreviewedOutput(const model::Node& node) -> int;

/// `node` and every node wired into it, upstream along any wire, with the wires between them.
/// Without what only the canvas sees (positions, expanded, preview off), so moving a node doesn't
/// count as an edit.
auto UpstreamPart(const model::Graph& graph, const std::string& node) -> model::Graph;

/// UpstreamPart without its settings' values (each ParamDef at 0, no depths): what a compiled
/// field's code depends on. Moving a slider, or a Number wire moving it, leaves it the same, so
/// only a change to it compiles the field again; values are uniforms.
auto UpstreamShape(const model::Graph& graph, const std::string& node) -> model::Graph;

/// Of `nodes`, those whose UpstreamPart differs between `before` and `after`.
auto EditedNodes(const model::Graph& before,
                 const model::Graph& after,
                 const std::vector<std::string>& nodes) -> std::vector<std::string>;

/// The nodes of `after` whose output an edit from `before` may have changed: those edited or
/// rewired, and everything downstream of them.
auto NodesAfterEdit(const model::Graph& before, const model::Graph& after) -> std::set<std::string>;
/// `nodes` and every node downstream of them, along any wire.
auto WithDownstream(const model::Graph& graph, std::set<std::string> nodes)
    -> std::set<std::string>;
/// The nodes whose output moves because a Number wired into a setting went from its value in
/// `before` to another in `now`: those with the setting, and everything downstream of them.
auto NodesMovedBySignals(const model::Graph& graph,
                         const model::SignalValues& before,
                         const model::SignalValues& now) -> std::set<std::string>;

/// A preview's key: its scene and node, so two scenes' same-id nodes never share one.
auto PreviewKey(const std::string& sceneId, const std::string& node) -> std::string;

} // namespace gv::thumbnails
