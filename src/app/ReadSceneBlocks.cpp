// A scene's nodes and wires as blocks (ReadSceneBlocks.hpp): its levels, what's on each, and the
// wires between them. BlockRows.cpp reads what's on one node.

#include "app/ReadSceneBlocks.hpp"

#include "app/BlockRows.hpp"
#include "app/LevelContext.hpp"
#include "app/PaperLook.hpp"
#include "graphview/Displays.hpp"
#include "graphview/ScreenPictures.hpp"
#include "model/Groups.hpp"
#include "thumbnails/FieldPreview.hpp"
#include "thumbnails/PreviewTriggers.hpp"

#include <algorithm>
#include <optional>

namespace gv::app {

using graphview::Block;
using graphview::BlockLevel;
using graphview::BlockPin;
using graphview::BlockRow;
using graphview::BlockWire;

namespace {

/// A field's preview's, and a display's.
constexpr float kOwnShape =
    static_cast<float>(thumbnails::kPreviewWidth) / thumbnails::kPreviewHeight;

/// The scene's graph, or the graph in a group.
struct Place {
    const model::Graph& graph;
    const model::Node* group{nullptr}; //!< The group round it. Null: it's the scene.
    const Block* groupBlock{nullptr};  //!< `group`'s, on the level at `parent`.
    std::vector<std::string> path{};   //!< BlockLevel::path.
    std::string name{};
    int parent{-1};
};

// --- Blocks -------------------------------------------------------------------------------------

/// Adds the textures that a pin of `node`'s group leads to, but that have no row: the preset
/// doesn't ask for them, and nothing is wired to the group's pin.
void AppendTexturesForEdge(Block& block, const model::Node& node, const Place& place)
{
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
                                  .pin = BlockPin{pin, graphview::Carries::Picture}});
    }
}

/// Whether what waits behind the block's "+ 9 more" shows: kept as an open heading is.
auto ShowsMore(const model::Node& node, const NodeContext& context) -> bool
{
    const std::string heading = HeadingOfRow(graphview::kMoreRow).value();
    return !context.FoldsCanClose() || context.IsFoldOpen(node, heading);
}

/// Whether a block's sliders are hidden: as on all blocks, or if its own button was pressed since,
/// the other way round. That's kept as an open heading is.
auto HidesSliders(const model::Node& node, const LevelReading& reading) -> bool
{
    const std::string button = HeadingOfRow(graphview::kSlidersRow).value();
    const bool isPressed =
        reading.context.FoldsCanClose() && reading.context.IsFoldOpen(node, button);
    return reading.hidesSliders != isPressed;
}

/// `asRead`: `node`, or what stands for it in the flat graph, which `reading` is of.
auto ReadBlock(const model::Node& node, const model::Node& asRead, const LevelReading& reading)
    -> Block
{
    return {.id = node.id,
            .title = NodeTitle(asRead, reading.context),
            .type = model::Def(node.type).jsonName,
            .x = node.x,
            .y = node.y,
            .isCollapsed = !node.expanded,
            .showsMore = ShowsMore(asRead, reading.context),
            .hidesSliders = HidesSliders(asRead, reading),
            .rows = ReadRows(asRead, reading),
            .width = reading.leavesRoomForControls ? BlockWidthOf(node.type) : 0.f};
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

/// Has the setting `port` leads to show its value from `outside`, the row of the group's slider.
/// Not its amount: that's set on the group.
void ShowValueFromOutside(BlockLevel& level, const model::GroupPort& port, const BlockRow& outside)
{
    const auto block = std::ranges::find(level.blocks, port.node, &Block::id);
    if (block == level.blocks.end())
        return;

    const auto row = std::ranges::find(block->rows, SettingPinId(port.param), &BlockRow::id);
    const bool haveSettings = row != block->rows.end() && row->setting && outside.setting;
    if (!haveSettings)
        return;

    row->setting->now = outside.setting->now;
    row->setting->nowNumber = outside.setting->nowNumber;
    row->setting->amount.reset();
}

/// From the group's sliders that a wire outside moves, to the settings they pass it on to.
void AddWiresFromSliders(BlockLevel& level, const Place& place)
{
    for (const model::GroupPort& port : model::ParamsOf<model::GroupParams>(*place.group).settings)
    {
        const std::string slider = SettingPinId(model::SettingName(port));
        const BlockRow* outside = FindRow(*place.groupBlock, slider);
        const bool isMoved = outside != nullptr && outside->pin->wires > 0;

        if (!isMoved)
            continue;

        AddWire(level, {.from = {"", slider},
                        .to = {port.node, SettingPinId(port.param)},
                        .carries = graphview::Carries::Number});
        ShowValueFromOutside(level, port, *outside);
    }
}

/// Inside a group: from its input pins to the nodes they lead to, and from the nodes to its output
/// pins.
void AddWiresFromPins(BlockLevel& level, const Place& place)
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
}

// --- Levels -------------------------------------------------------------------------------------

/// The inside of `group`, whose block is `block` on the level at `parent`.
auto InsideOf(const Place& place, const model::Node& group, const Block& block, int parent) -> Place
{
    Place inside{.graph = *model::ParamsOf<model::GroupParams>(group).inner,
                 .group = &group,
                 .groupBlock = &block,
                 .path = place.path,
                 .name = block.title,
                 .parent = parent};
    inside.path.push_back(group.id);
    return inside;
}

class SceneReader
{
public:
    SceneReader(NodeContext& app, const BlockScreens& screens)
        : m_app(app)
        , m_screens(screens)
        , m_signals(app.Signals())
        , m_flat(model::HasGroups(app.SceneGraph()) ? model::FlattenGroups(app.SceneGraph())
                                                    : model::FlatGraph{})
        , m_flatContext(app, m_flat.graph, m_signals)
        , m_flatReading(ReadLevelWith(m_flatContext, m_signals))
    {
        m_flatReading.leavesRoomForControls = screens.leaveRoomForControls;
        m_flatReading.hidesSliders = screens.hideSliders;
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
        LevelContext context(m_app, place.graph, signals);
        LevelReading reading = ReadLevelWith(context, signals);
        reading.leavesRoomForControls = m_screens.leaveRoomForControls;
        reading.hidesSliders = m_screens.hideSliders;

        for (const model::Node& node : place.graph.nodes)
        {
            const model::Node* inFlat = FlatNodeOf(node, place);
            m_flatContext.ReadFoldsAs(node.id);
            level.blocks.push_back(inFlat != nullptr ? ReadBlock(node, *inFlat, m_flatReading)
                                                     : ReadBlock(node, node, reading));
            AppendTexturesForEdge(level.blocks.back(), node, place);
            AddScreen(level.blocks.back(), node, place);
        }

        AddWiresBetweenNodes(level, place.graph);
        if (place.group != nullptr)
        {
            AddWiresFromPins(level, place);
            AddWiresFromSliders(level, place);
        }

        for (size_t i = 0; i < level.blocks.size(); ++i)
        {
            const model::Node& node = place.graph.nodes[i];
            if (node.type == model::NodeType::Group)
                level.blocks[i].inside = ReadLevel(InsideOf(place, node, level.blocks[i], index));
        }

        m_scene.levels[static_cast<size_t>(index)] = std::move(level);
        return index;
    }

    /// Its display if its type has one, or else the picture it makes, if any.
    void AddScreen(Block& block, const model::Node& node, const Place& place) const
    {
        if (!m_screens.areOn || !node.preview)
            return;

        const graphview::Screen display = graphview::DisplayOfType(block.type);
        if (display != graphview::Screen::None)
        {
            AddDisplay(block, display, node, place);
            return;
        }

        AddPicture(block, node, place);
    }

    void AddDisplay(Block& block,
                    graphview::Screen display,
                    const model::Node& node,
                    const Place& place) const
    {
        block.screen = display;
        block.screenShape = kOwnShape;

        if (!m_screens.heightsOf)
            return;

        std::vector<std::string> path = place.path;
        path.push_back(node.id);
        block.samples = m_screens.heightsOf(FlatIdOf(m_flat, path));
    }

    void AddPicture(Block& block, const model::Node& node, const Place& place) const
    {
        const bool isPicture = thumbnails::HasPicturePreview(node);
        const bool hasPreview =
            isPicture || thumbnails::HasPreview(node) || thumbnails::HasObjectPreview(node);
        if (!hasPreview)
            return;

        block.picture = WhosePicture(place.path, node, ShownOutput(node));
        if (block.picture.empty()) // a group's pin that leads nowhere
            return;

        block.screen = graphview::Screen::Picture;
        block.screenShape = isPicture ? ShapeOfPicture(block, node, place) : kOwnShape;
    }

    /// The shape of what the block's screen shows just now, so that it's edge to edge: a video's
    /// own, or the Library's picture of a preset. Until there's anything, the scene's.
    auto ShapeOfPicture(const Block& block, const model::Node& node, const Place& place) const
        -> float
    {
        const bool isItself = place.group == nullptr && node.type != model::NodeType::Group;
        const model::Node* shown = isItself ? &node : m_flat.graph.Find(block.picture);
        const auto picture = shown != nullptr ? ChooseNodePicture(*shown, m_app)
                                              : std::optional<NodePictureChoice>();
        if (!picture)
            return m_screens.pictureShape;
        if (picture->hasOwn && picture->own.aspect > 0.f)
            return picture->own.aspect;

        const bool showsLibrarys = !picture->presetFile.empty();
        return showsLibrarys ? graphview::ScreenPicture{}.shape : m_screens.pictureShape;
    }

    /// The output `node`'s preview is of. -1: none, it's the viewport.
    static auto ShownOutput(const model::Node& node) -> int
    {
        if (thumbnails::HasPreview(node))
            return thumbnails::PreviewedOutput(node);
        if (thumbnails::HasObjectPreview(node))
            return thumbnails::ObjectOutput(node);

        return thumbnails::PicturedOutput(node);
    }

    /// The picture of an output (-1: none, it's the viewport) of `node`, in the groups `path`. A
    /// group's is that of the output inside which its pin stands for.
    auto WhosePicture(std::vector<std::string> path, const model::Node& node, int output) const
        -> std::string
    {
        path.push_back(node.id);
        if (node.type != model::NodeType::Group)
        {
            const std::string id = FlatIdOf(m_flat, path);
            const bool isItsOwn = output <= 0 || output == thumbnails::PreviewedOutput(node);
            return isItsOwn ? id : PictureOfOutput(id, output);
        }

        const auto& pins = model::ParamsOf<model::GroupParams>(node).outputs;
        const model::GroupPort& pin = pins[static_cast<size_t>(output)];
        const model::Node* inner = model::InnerNode(node, pin.node);
        return inner != nullptr ? WhosePicture(std::move(path), *inner, pin.index) : std::string();
    }

    /// What stands for `node` in the flat graph, if it's in a group. A group itself isn't there.
    auto FlatNodeOf(const model::Node& node, const Place& place) const -> const model::Node*
    {
        const bool isReadAsItIs = place.group == nullptr || node.type == model::NodeType::Group;
        if (isReadAsItIs)
            return nullptr;

        std::vector<std::string> path = place.path;
        path.push_back(node.id);
        return m_flat.graph.Find(FlatIdOf(m_flat, path));
    }

    /// The Number values of the nodes at `place`, by their ids there. None inside a group without
    /// groups: nothing is read by those ids.
    auto SignalsOn(const Place& place) const -> model::SignalValues
    {
        if (place.group == nullptr)
            return m_signals;

        model::SignalValues values;
        if (!model::HasGroups(place.graph))
            return values;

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
    BlockScreens m_screens;
    model::SignalValues m_signals;
    model::FlatGraph m_flat; //!< Empty when there are no groups.
    LevelContext m_flatContext;
    LevelReading m_flatReading; //!< For the nodes in groups.
    graphview::SceneBlocks m_scene;
};

} // namespace

auto ReadSceneBlocks(NodeContext& app, const BlockScreens& screens) -> graphview::SceneBlocks
{
    // Controls are measured in the look they're drawn in.
    std::optional<PaperLook> look;
    if (screens.leaveRoomForControls)
        look.emplace();

    return SceneReader(app, screens).Read();
}

} // namespace gv::app
