// A scene's nodes and wires as blocks (ReadSceneBlocks.hpp): its levels, what's on each, and the
// wires between them. BlockRows.cpp reads what's on one node.

#include "app/ReadSceneBlocks.hpp"

#include "app/BlockRows.hpp"
#include "app/LevelContext.hpp"
#include "model/Groups.hpp"

namespace gv::app {

using graphview::Block;
using graphview::BlockLevel;
using graphview::BlockPin;
using graphview::BlockRow;
using graphview::BlockWire;

namespace {

/// The scene's graph, or the graph in a group.
struct Place {
    const model::Graph& graph;
    const model::Node* group{nullptr}; //!< The group round it. Null: it's the scene.
    std::vector<std::string> path{};   //!< BlockLevel::path.
    std::string name{};
    int parent{-1};
    SettingsMovedFromOutside moved{}; //!< Its nodes' settings that a wire outside `group` moves.
};

// --- Blocks -------------------------------------------------------------------------------------

/// Adds the rows today's canvas leaves out, for want of a wire on `node` itself, but that a wire
/// from the edge of its group needs a pin on: a hidden or folded setting, a texture.
void AppendRowsForEdge(Block& block,
                       const model::Node& node,
                       const Place& place,
                       const LevelReading& level)
{
    for (const auto& [setting, now] : place.moved)
    {
        const int param = setting.first == node.id ? model::ParamIndex(node, setting.second) : -1;
        const bool isMissing =
            param >= 0 && FindRow(block, SettingPinId(setting.second)) == nullptr;

        if (isMissing)
            block.rows.push_back(ReadParamRow(node, param, level));
    }

    if (place.group == nullptr)
        return;

    for (const model::GroupPort& port : model::ParamsOf<model::GroupParams>(*place.group).inputs)
    {
        const std::string pin = InputPinId(port.index, port.texture);
        const bool isTexture = port.node == node.id && !port.texture.empty();

        if (isTexture && FindRow(block, pin) == nullptr)
            block.rows.push_back({.kind = BlockRow::Kind::Input,
                                  .id = pin,
                                  .name = "Texture: " + port.texture,
                                  .pin = BlockPin{pin, graphview::WireKind::Picture}});
    }
}

auto ReadBlock(const model::Node& node, const Place& place, const LevelReading& level) -> Block
{
    Block block{.id = node.id,
                .title = NodeTitle(node, level.context),
                .type = model::Def(node.type).jsonName,
                .x = node.x,
                .y = node.y,
                .isCollapsed = !node.expanded,
                .rows = ReadRows(node, level)};
    AppendRowsForEdge(block, node, place, level);
    return block;
}

// --- Wires --------------------------------------------------------------------------------------

/// Adds `wire`, if both its pins are there. The edge's always are.
void AddWire(BlockLevel& level, BlockWire wire)
{
    BlockPin* from = FindPin(level, wire.from);
    BlockPin* to = FindPin(level, wire.to);
    const bool isLoose =
        (from == nullptr && !wire.from.block.empty()) || (to == nullptr && !wire.to.block.empty());

    if (isLoose)
        return;

    for (BlockPin* pin : {from, to})
    {
        if (pin != nullptr)
            ++pin->wires;
    }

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

/// Inside a group: from its input pins to the nodes they lead to, from the nodes to its output
/// pins, and from its sliders that a wire outside moves to the settings they pass it on to.
void AddWiresFromEdge(BlockLevel& level, const Place& place)
{
    const auto& ports = model::ParamsOf<model::GroupParams>(*place.group);

    for (int input = 0; input < static_cast<int>(ports.inputs.size()); ++input)
    {
        const model::GroupPort& port = ports.inputs[static_cast<size_t>(input)];
        const auto kind = model::InputKind(*place.group, input);

        AddWire(level, {.from = {"", InputPinId(input, "")},
                        .to = {port.node, InputPinId(port.index, port.texture)},
                        .carries = WireKindOf(kind.value_or(model::PortKind::Picture))});
    }

    for (int output = 0; output < static_cast<int>(ports.outputs.size()); ++output)
    {
        const model::GroupPort& port = ports.outputs[static_cast<size_t>(output)];
        const model::OutputDef* inner = OutputAt(place.graph.Find(port.node), port.index);

        if (inner != nullptr)
            AddWire(level, {.from = {port.node, OutputPinId(*inner)},
                            .to = {"", OutputPinId(*OutputAt(place.group, output))},
                            .carries = WireKindOf(inner->kind)});
    }

    for (const model::GroupPort& port : ports.settings)
    {
        if (place.moved.contains({port.node, port.param}))
            AddWire(level, {.from = {"", SettingPinId(model::SettingName(port))},
                            .to = {port.node, SettingPinId(port.param)},
                            .carries = graphview::WireKind::Number});
    }
}

// --- Levels -------------------------------------------------------------------------------------

/// The inside of `group`, whose block is `block` on the level at `parent`.
auto InsideOf(const Place& place, const model::Node& group, const Block& block, int parent) -> Place
{
    const auto& params = model::ParamsOf<model::GroupParams>(group);
    Place inside{.graph = *params.inner,
                 .group = &group,
                 .path = place.path,
                 .name = block.title,
                 .parent = parent};
    inside.path.push_back(group.id);

    for (const model::GroupPort& port : params.settings)
    {
        const BlockRow* row = FindRow(block, SettingPinId(model::SettingName(port)));
        const bool isMoved = row != nullptr && row->pin->wires > 0;

        if (isMoved)
            inside.moved[{port.node, port.param}] = row->setting ? row->setting->now : std::nullopt;
    }
    return inside;
}

class SceneReader
{
public:
    explicit SceneReader(NodeContext& app)
        : m_app(app)
        , m_signals(app.Signals())
    {
        if (model::HasGroups(app.SceneGraph()))
            m_flat = model::FlattenGroups(app.SceneGraph());
    }

    auto Read() -> graphview::SceneBlocks
    {
        ReadLevel({.graph = m_app.SceneGraph()});
        return std::move(m_scene);
    }

private:
    /// Adds the level at `place`, and after it the insides of its groups. Returns where it is.
    auto ReadLevel(const Place& place) -> int
    {
        const int index = static_cast<int>(m_scene.levels.size());
        m_scene.levels.emplace_back();

        BlockLevel level{.path = place.path, .name = place.name, .parent = place.parent};
        const model::SignalValues signals = SignalsOn(place);
        LevelContext context(m_app, place.graph, m_flat, place.path, signals);
        const LevelReading reading = ReadLevelWith(context, signals, place.moved);

        for (const model::Node& node : place.graph.nodes)
            level.blocks.push_back(ReadBlock(node, place, reading));

        AddWiresBetweenNodes(level, place.graph);
        if (place.group != nullptr)
            AddWiresFromEdge(level, place);

        for (size_t i = 0; i < level.blocks.size(); ++i)
        {
            const model::Node& node = place.graph.nodes[i];
            if (node.type == model::NodeType::Group)
                level.blocks[i].inside = ReadLevel(InsideOf(place, node, level.blocks[i], index));
        }

        m_scene.levels[static_cast<size_t>(index)] = std::move(level);
        return index;
    }

    /// The Number values of the nodes at `place`, by their ids there.
    auto SignalsOn(const Place& place) const -> model::SignalValues
    {
        if (place.group == nullptr)
            return m_signals;

        model::SignalValues values;
        for (const model::Node& node : place.graph.nodes)
        {
            for (int output = 0; output < static_cast<int>(model::Outputs(node).size()); ++output)
            {
                const auto value = SignalOf(place.path, node, output);
                if (value)
                    values[model::SignalKey(node.id, output)] = *value;
            }
        }
        return values;
    }

    /// The value of `node`'s output, for a node in the groups `path`. Nullopt: it has none.
    auto SignalOf(std::vector<std::string> path, const model::Node& node, int output) const
        -> std::optional<float>
    {
        path.push_back(node.id);

        if (node.type == model::NodeType::Group)
        {
            const model::GroupPort& port =
                model::ParamsOf<model::GroupParams>(node).outputs[static_cast<size_t>(output)];
            const model::Node* inner = model::InnerNode(node, port.node);
            return inner != nullptr ? SignalOf(path, *inner, port.index) : std::nullopt;
        }

        const auto found = m_signals.find(model::SignalKey(FlatIdOf(m_flat, path), output));
        return found != m_signals.end() ? std::optional(found->second) : std::nullopt;
    }

    NodeContext& m_app;
    model::SignalValues m_signals;
    model::FlatGraph m_flat; //!< Empty when there are no groups.
    graphview::SceneBlocks m_scene;
};

} // namespace

auto ReadSceneBlocks(NodeContext& app) -> graphview::SceneBlocks
{
    return SceneReader(app).Read();
}

} // namespace gv::app
