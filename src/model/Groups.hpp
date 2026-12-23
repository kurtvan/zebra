#pragma once

// Groups: nodes collapsed into one Group node (GroupParams). The node's definition is
// model/nodes/GroupNode.cpp; these are the helpers the rest of the model shares about its inside.

#include "model/Graph.hpp"
#include "model/nodes/NodeDef.hpp"

#include <string>

namespace gv::model {

/// The name of the group param that shows `setting` (an inner node's param): "<node>.<param>".
auto SettingName(const GroupPort& setting) -> std::string;
/// The inner node of `group` (a Group node) called `id`, or null.
auto InnerNode(const Node& group, const std::string& id) -> const Node*;
auto InnerNode(Node& group, const std::string& id) -> Node*;

} // namespace gv::model
