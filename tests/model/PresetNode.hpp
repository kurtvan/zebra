// A preset node with a preset chosen, for the tests that compile one: a preset node with none
// draws nothing. The file needn't exist.

#pragma once

#include "model/Performance.hpp"

#include <string>

namespace gv::test {

/// Gives `node`, a preset node, a preset.
inline void ChoosePreset(model::Node& node)
{
    model::ParamsOf<model::MilkdropPresetParams>(node).path = "/test.milk";
}

/// Adds a preset node with a preset chosen to `graph`.
inline auto AddPresetNode(model::Graph& graph) -> std::string
{
    const std::string id = model::AddNode(graph, model::NodeType::MilkdropPreset, 0, 0);
    ChoosePreset(*graph.Find(id));
    return id;
}

} // namespace gv::test
