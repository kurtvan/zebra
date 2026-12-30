// A scene's nodes and wires as blocks (ReadSceneBlocks.hpp). BlockRows.cpp reads what's on a node.

#include "app/ReadSceneBlocks.hpp"

#include "app/BlockRows.hpp"

namespace gv::app {

using graphview::Block;
using graphview::BlockLevel;
using graphview::BlockPin;
using graphview::BlockWire;

namespace {

auto ReadBlock(const model::Node& node, const LevelReading& level) -> Block
{
    return {.id = node.id,
            .title = NodeTitle(node, level.context),
            .type = model::Def(node.type).jsonName,
            .x = node.x,
            .y = node.y,
            .isCollapsed = !node.expanded,
            .rows = ReadRows(node, level)};
}

/// Adds `wire`, if both its pins are there.
void AddWire(BlockLevel& level, BlockWire wire)
{
    BlockPin* from = FindPin(level, wire.from);
    BlockPin* to = FindPin(level, wire.to);

    if (from == nullptr || to == nullptr)
        return;

    ++from->wires;
    ++to->wires;
    level.wires.push_back(std::move(wire));
}

/// `node`'s output `index`, or null.
auto OutputAt(const model::Node* node, int index) -> const model::OutputDef*
{
    const auto outputs =
        node != nullptr ? model::Outputs(*node) : std::span<const model::OutputDef>();
    const bool exists = index >= 0 && index < static_cast<int>(outputs.size());
    return exists ? &outputs[static_cast<size_t>(index)] : nullptr;
}

/// Whether `wire` goes into a setting `to` no longer has.
auto IsBroken(const model::Node& to, const model::Wire& wire) -> bool
{
    const int param = model::ParamIndex(to, wire.param);
    return param >= 0 && model::ParamsFor(to)[static_cast<size_t>(param)].lost;
}

void AddWiresBetweenNodes(BlockLevel& level, const model::Graph& graph)
{
    for (const model::Wire& wire : graph.wires)
    {
        const model::OutputDef* output = OutputAt(graph.Find(wire.fromNode), wire.fromOutput);
        const model::Node* to = graph.Find(wire.toNode);

        if (output == nullptr || to == nullptr)
            continue;

        AddWire(level, {.from = {wire.fromNode, OutputPinId(*output)},
                        .to = {wire.toNode, PinIdInto(*to, wire)},
                        .carries = WireKindOf(output->kind),
                        .isBroken = IsBroken(*to, wire)});
    }
}

} // namespace

auto ReadSceneBlocks(NodeContext& app) -> graphview::SceneBlocks
{
    const LevelReading reading{app, app.Signals()};
    BlockLevel level;

    for (const model::Node& node : app.SceneGraph().nodes)
        level.blocks.push_back(ReadBlock(node, reading));

    AddWiresBetweenNodes(level, app.SceneGraph());
    return {.levels = {std::move(level)}};
}

} // namespace gv::app
