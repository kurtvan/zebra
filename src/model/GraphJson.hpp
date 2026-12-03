#pragma once

// Show files: one scene's node graph (its nodes and wires) read from and written to JSON, in the current format.
// Each node's own settings are read and written by its NodeDef (model/nodes/); PerformanceJson.cpp calls these per scene.

#include "model/Graph.hpp"
#include "model/PerformanceJson.hpp"

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace gv::model {

/// A scene's graph as saved: its nodes in order, then its wires sorted so saves are stable.
auto GraphJson(const Graph& graph) -> nlohmann::json;

/// Reads a scene's graph. Nodes of unknown types and wires to unknown inputs or settings are left out, with a warning.
auto ParseGraph(const nlohmann::json& object, const std::string& path, std::vector<Issue>& issues) -> Graph;

} // namespace gv::model
