#pragma once

// Groups: nodes collapsed into one Group node (GroupParams) and back. GroupNodes and UngroupNode are the
// edits (GroupEdits.cpp). Flatten lays every group's nodes out in one graph, wired through its pins
// (GroupFlatten.cpp): validation, signals and the engine see that, so nothing else needs to know about groups.

#include "model/Graph.hpp"
#include "model/nodes/NodeDef.hpp"

#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace gv::model {

struct Performance;

// --- Edits (pure; validation is the caller's job, see TryEditGraph) -------------------------------

/// Whether nodes `ids` can be grouped: at least one, every one in `graph`, and not the viewport.
auto CanGroup(const Graph& graph, const std::vector<std::string>& ids) -> bool;
/// Moves nodes `ids` into a new Group node at their top-left, in the place of the first of them. Each wire
/// into the nodes from outside becomes an input pin (a wire into a setting becomes the setting's slider on
/// the group), and each output wired out becomes an output pin; the wires then go to and from the group.
/// Returns the group's id, or "" if refused (CanGroup).
auto GroupNodes(Graph& graph, const std::vector<std::string>& ids) -> std::string;
/// Puts group `id`'s nodes back in its place, wired as they were through its pins. A node whose id is taken
/// meanwhile gets a new one. Returns their ids, or none if `id` isn't a group.
auto UngroupNode(Graph& graph, const std::string& id) -> std::vector<std::string>;

/// Whether group `group` shows inner node `node`'s param `param` as a slider.
auto ShowsSetting(const Node& group, const std::string& node, const std::string& param) -> bool;
/// Shows inner node `node`'s param `param` as a slider on group `group`, after its others, with the
/// setting's depth. False if it's shown already or the inner node has no such param.
auto ShowSetting(Node& group, const std::string& node, const std::string& param) -> bool;
/// Takes that slider off the group, giving its depth back to the inner node. A wire into it is dropped by the
/// next FollowWires. False if it wasn't shown.
auto HideSetting(Node& group, const std::string& node, const std::string& param) -> bool;

/// The name of the group param that shows `setting` (an inner node's param): "<node>.<param>".
auto SettingName(const GroupPort& setting) -> std::string;
/// The inner node of `group` (a Group node) called `id`, or null.
auto InnerNode(const Node& group, const std::string& id) -> const Node*;
auto InnerNode(Node& group, const std::string& id) -> Node*;
/// The graph inside the groups `path`, outermost first: `graph` itself if there are none. Null: one
/// of them is gone.
auto GraphInside(const Graph& graph, std::span<const std::string> path) -> const Graph*;
auto GraphInside(Graph& graph, std::span<const std::string> path) -> Graph*;

// --- The flat graph --------------------------------------------------------------------------------

/// True if `graph` has a Group node.
auto HasGroups(const Graph& graph) -> bool;

/// What the nodes inside a group are called in the flat graph (FlatIdOf reads it).
struct GroupIds {
    std::map<std::string, std::string> renamed; //!< From their ids with only the group laid out.
    std::map<std::string, GroupIds> groups;     //!< The groups inside it, by id.
};

/// A graph with its groups laid out (FlattenGroups).
struct FlatGraph {
    Graph graph;
    /// For each node of the flat graph, the node of the grouped graph it came from: itself, or its group.
    std::map<std::string, std::string> origin;
    /// Each group output's port in the flat graph, by the output's SignalKey.
    std::map<std::string, std::pair<std::string, int>> outputs;
    std::map<std::string, GroupIds> groups; //!< Its groups, by id.
};

/// `graph` with every Group node (nested ones too) replaced by the nodes inside it, wired through its pins.
/// A group's slider depths become its inner nodes'. Inner nodes keep their ids unless the id is taken, then
/// get "<group>/<id>". A wire through a pin that leads nowhere is left out.
auto FlattenGroups(const Graph& graph) -> FlatGraph;
/// What the flat graph calls an ordinary node (not a group): `path` is the ids of the groups it's in,
/// outermost first, then its own.
auto FlatIdOf(const FlatGraph& flat, std::span<const std::string> path) -> std::string;
/// FlattenGroups' graph.
auto Flatten(const Graph& graph) -> Graph;
/// `performance` with every scene's graph flattened: what the engine plays.
auto FlattenScenes(const Performance& performance) -> Performance;

/// Where `node`'s output `output` comes from in Flatten(graph): the node itself, or for a group the inner
/// output its pin stands for. Nullopt if a group's pin leads nowhere.
auto FlatOutput(const Graph& graph, const std::string& node, int output)
    -> std::optional<std::pair<std::string, int>>;

/// ValidateGraph for a graph with groups: the flat graph's errors, each put on the node of `graph` it came
/// from, after the groups' own.
auto ValidateGroupedGraph(const Graph& graph) -> std::vector<GraphError>;
/// EvaluateSignals for a graph with groups: the flat graph's values, and each group's Number outputs'
/// under the group's own SignalKeys.
auto EvaluateGroupedSignals(const Graph& graph, const SignalInputs& inputs) -> SignalValues;

} // namespace gv::model
