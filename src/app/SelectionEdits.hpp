#pragma once

// Duplicating, grouping, folding and previewing what's selected: which nodes it's for, what it
// does to the graph, and what it's called for undo. Both graphs do it with this: the 2D one in
// GraphEditorActions.cpp and GraphEditorGroups.cpp, the 3D one in Graph3DSelection.cpp. Pure.

#include "model/Graph.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace gv::app {

/// Those of `nodes` that can be copied: not the Viewport, as there's one in a scene.
auto CopyableAmong(const model::Graph& graph, const std::vector<std::string>& nodes)
    -> std::vector<std::string>;
/// Copies them, a bit down and right of the originals, so that both can be seen. Returns the
/// copies.
auto CopyBeside(model::Graph& graph, const std::vector<std::string>& nodes)
    -> std::vector<std::string>;
auto DuplicateLabel(std::size_t nodes) -> const char*;

/// Whether `node` has a preview to switch in the 2D graph.
auto CanPreview(const model::Node& node) -> bool;
/// Whether it has one that the 3D graph shows: not a Number node's graph, or an Audio node's meter.
auto HasScreenPreview(const model::Node& node) -> bool;

/// Folds these up, or opens them.
void SetExpanded(model::Graph& graph, const std::vector<std::string>& nodes, bool isExpanded);
auto ExpandLabel(bool isExpanded, std::size_t nodes) -> const char*;
/// Switches the previews of those that have one.
void SetPreview(model::Graph& graph, const std::vector<std::string>& nodes, bool isOn);
auto PreviewLabel(bool isOn, std::size_t nodes) -> const char*;

inline constexpr const char* kGroupLabel = "Group Nodes";

/// Why these can't go in a group, in words for the artist. Empty: nothing needs saying.
auto WhyNotGrouped(const model::Graph& graph, const std::vector<std::string>& nodes)
    -> std::vector<model::GraphError>;

auto GroupsAmong(const model::Graph& graph, const std::vector<std::string>& nodes)
    -> std::vector<std::string>;
/// Returns what was in them.
auto UngroupEach(model::Graph& graph, const std::vector<std::string>& groups)
    -> std::vector<std::string>;
auto UngroupLabel(std::size_t groups) -> const char*;

} // namespace gv::app
