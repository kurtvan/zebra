// Lays out blocks, a level at a time. See LayOut.hpp.

#include "graphview/LayOut.hpp"

#include "graphview/Face.hpp"
#include "graphview/FaceWords.hpp"
#include "graphview/Places.hpp"
#include "graphview/Wiring.hpp"
#include "graphview/Words.hpp"

#include <algorithm>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace gv::graphview {

namespace {

constexpr float kGroupHalfWidth = 160.0f;

// --- Rows ---------------------------------------------------------------------------------------

/// Whether a wire's number stands in for the setting's own, instead of moving it by an amount.
auto IsReplaced(const BlockSetting& setting) -> bool
{
    return setting.now && !setting.amount;
}

auto SettingOf(const BlockSetting& read) -> Setting
{
    const auto value = static_cast<float>(IsReplaced(read) ? *read.now : read.value);
    return {.low = static_cast<float>(read.low),
            .high = static_cast<float>(read.high),
            .smallest = read.isLogarithmic ? static_cast<float>(read.smallest) : 0.0f,
            .value = value,
            .amount = read.amount.value_or(1.0f),
            .now = static_cast<float>(read.now.value_or(read.value)),
            .isMoved = read.now && read.amount,
            .isWhole = read.isWhole,
            .number = PlainLetters(IsReplaced(read) ? read.nowNumber : read.number)};
}

auto KindOf(const BlockRow& row) -> Row::Kind
{
    switch (row.kind)
    {
        case BlockRow::Kind::Checkbox:
            return Row::Kind::Checkbox;
        case BlockRow::Kind::Heading:
            return Row::Kind::Heading;
        case BlockRow::Kind::Colour:
            return Row::Kind::Colour;
        case BlockRow::Kind::Text:
            return row.isWarning ? Row::Kind::Warning : Row::Kind::Note;
        default:
            return Row::Kind::Plain;
    }
}

/// What's written at the right of a row that has no slider or box there.
auto ValueOf(const BlockRow& row) -> std::string
{
    if (row.kind == BlockRow::Kind::Heading)
        return PlainLetters(row.text);
    if (row.kind != BlockRow::Kind::Choice || !row.setting)
        return {};
    return PlainLetters(IsReplaced(*row.setting) ? row.setting->nowNumber : row.setting->number);
}

auto IsOn(const BlockRow& row) -> bool
{
    if (row.kind != BlockRow::Kind::Checkbox || !row.setting)
        return row.isOpen;
    return row.setting->now.value_or(row.setting->value) >= 0.5;
}

/// `wide`: how much room there is for a note.
auto RowOf(BlockRow&& read, float wide, std::vector<Setting>& settings) -> Row
{
    constexpr int kMostLines = 4;
    Row row{.name = PlainLetters(read.name),
            .kind = KindOf(read),
            .id = read.pin ? std::move(read.pin->id) : std::move(read.id),
            .value = ValueOf(read),
            .isOn = IsOn(read),
            .isBesideLast = read.isBesideLast && !read.pin, // two pins need two lines
            .colour = read.colour.value_or(Vec3{}),
            .isPartOfColour = read.isPartOfColour,
            .controlHeight = read.controlHeight,
            .staysInReach = read.staysInReach};

    if (read.kind == BlockRow::Kind::Text)
        row.lines = BreakIntoLines(PlainLetters(read.text), kNoteSize, wide, kMostLines);
    if (read.kind == BlockRow::Kind::Slider && read.setting)
    {
        row.setting = static_cast<int>(settings.size());
        row.hasAmount = read.setting->amount.has_value();
        settings.push_back(SettingOf(*read.setting));
    }
    if (read.pin)
    {
        const bool isOutput = read.kind == BlockRow::Kind::Output;
        (isOutput ? row.output : row.input) = read.pin->carries;
        row.isWired = read.pin->wires > 0;
        row.isFollowing = row.isWired && row.setting >= 0 && !row.hasAmount;
    }
    return row;
}

// --- Nodes --------------------------------------------------------------------------------------

/// A node's one output stands at its title. Several each have a row.
auto HasOneOutput(const Block& block) -> bool
{
    return std::ranges::count(block.rows, BlockRow::Kind::Output, &BlockRow::kind) == 1;
}

/// Puts a node's top left corner there, in the graph's units.
void PlaceAt(Node& node, float left, float top)
{
    node.centre = {left + node.half.x, top - node.half.y, 0.0f};
}

/// Takes the block's rows. A panel isn't a line on the node, and neither is its only output.
void AddRows(Node& node, Block& block, std::vector<Setting>& settings)
{
    const bool hasOneOutput = HasOneOutput(block);
    const float wide = 2.0f * (node.half.x - kFaceMargin);
    node.rows.reserve(block.rows.size());

    for (BlockRow& row : block.rows)
    {
        if (row.kind == BlockRow::Kind::Panel)
        {
            node.panel = std::move(row.id);
            continue;
        }
        if (hasOneOutput && row.kind == BlockRow::Kind::Output && row.pin)
        {
            node.output = row.pin->carries;
            node.outputId = std::move(row.pin->id);
            node.outputName = PlainLetters(row.name);
            continue;
        }
        node.rows.push_back(RowOf(std::move(row), wide, settings));
    }

    if (!node.rows.empty())
        node.rows.front().isBesideLast = false;
}

auto NodeOf(Block&& block, std::vector<Setting>& settings) -> Node
{
    Node node{.title = PlainLetters(block.title),
              .screen = block.screen,
              .screenShape = block.screenShape,
              .picture = std::move(block.picture),
              .samples = std::move(block.samples),
              .inside = block.inside,
              .id = std::move(block.id),
              .isCollapsed = block.isCollapsed,
              .showsMore = block.showsMore,
              .hidesSliders = block.hidesSliders};
    if (node.IsGroup())
        node.half.x = kGroupHalfWidth;
    if (block.width > 0.0f)
        node.half.x = block.width * 0.5f;
    if (node.screen == Screen::Picture && !node.isCollapsed)
        node.half.x = HalfWidthFor(node.screenShape, node.half.x);

    AddRows(node, block, settings);
    LayOutRows(node);
    const Vec3 corner = OnLevel({block.x, block.y});
    PlaceAt(node, corner.x, corner.y);
    return node;
}

/// Lifts a node that lies over ones before it just clear of them, as today's canvas draws it.
void LiftOffOthers(std::vector<Node>& nodes, std::size_t place)
{
    constexpr float kClear = 8.0f; // more than a knob stands out
    Node& node = nodes[place];
    for (std::size_t i = 0; i < place; ++i)
    {
        const Node& other = nodes[i];
        const Vec3 off = other.centre - node.centre;
        const bool isOver = std::abs(off.x) < other.half.x + node.half.x &&
                            std::abs(off.y) < other.half.y + node.half.y;
        if (isOver)
            node.centre.z = std::max(node.centre.z, other.centre.z + kClear);
    }
}

// --- Wires --------------------------------------------------------------------------------------

/// Finds the pins of a level by the ids its wires have for them.
class PinFinder
{
public:
    explicit PinFinder(const std::vector<Node>& nodes)
        : m_nodes(nodes)
    {
        for (std::size_t i = 0; i < nodes.size(); ++i)
            m_places[nodes[i].id] = static_cast<int>(i);
    }

    auto Find(const BlockWireEnd& end, bool isInput) const -> std::optional<Pin>
    {
        const char* edge = isInput ? kOutputsNode : kInputsNode;
        const auto place = m_places.find(end.block.empty() ? edge : std::string_view(end.block));
        if (place == m_places.end())
            return std::nullopt;

        const Node& node = m_nodes[static_cast<std::size_t>(place->second)];
        if (!isInput && node.output && node.outputId == end.pin)
            return Pin{place->second, -1, false};

        const auto row = std::ranges::find_if(node.rows, [&](const Row& each) {
            return each.id == end.pin && (isInput ? each.input : each.output);
        });
        if (row == node.rows.end())
            return std::nullopt;
        return Pin{place->second, static_cast<int>(row - node.rows.begin()), isInput};
    }

private:
    const std::vector<Node>& m_nodes;
    std::unordered_map<std::string_view, int> m_places{};
};

void AddWires(Level& level, const std::vector<BlockWire>& wires)
{
    const PinFinder pins(level.nodes);
    level.wires.reserve(wires.size());
    for (const BlockWire& wire : wires)
    {
        const std::optional<Pin> from = pins.Find(wire.from, false);
        const std::optional<Pin> to = pins.Find(wire.to, true);
        if (from && to)
            level.wires.push_back({from->node, from->row, to->node, to->row, wire.isBroken});
    }
}

// --- A group's edge -----------------------------------------------------------------------------

/// A node inside `group` for the pins of it that wires on the inside use: its inputs and sliders
/// as outputs, or its outputs as inputs. The sliders are the group's own.
auto EdgeOf(const Node& group, const std::vector<BlockWire>& wires, bool isInputs) -> Node
{
    const auto isUsed = [&](const std::string& pin) {
        return std::ranges::any_of(wires, [&](const BlockWire& wire) {
            const BlockWireEnd& end = isInputs ? wire.from : wire.to;
            return end.block.empty() && end.pin == pin;
        });
    };

    Node edge{.title = isInputs ? group.title : "Output",
              .id = isInputs ? kInputsNode : kOutputsNode};
    if (!isInputs && group.output && isUsed(group.outputId))
        edge.rows.push_back({.name = group.outputName,
                             .input = group.output,
                             .isWired = true,
                             .id = group.outputId});
    for (const Row& row : group.rows)
    {
        const std::optional<Carries>& carries = isInputs ? row.input : row.output;
        if (!carries || !isUsed(row.id))
            continue;

        Row passedOn = row;
        passedOn.input = isInputs ? std::nullopt : carries;
        passedOn.output = isInputs ? carries : std::nullopt;
        passedOn.isWired = true;
        passedOn.hasAmount = passedOn.isBesideLast = false;
        passedOn.controlHeight = 0.0f; // it's on the group itself
        edge.rows.push_back(std::move(passedOn));
    }
    LayOutRows(edge);
    return edge;
}

/// Puts what comes into the group left of its inside, and what goes out right of it.
void AddEdges(Level& level, const Node& group, const std::vector<BlockWire>& wires)
{
    constexpr float kAside = 160.0f;
    const Rect inner = BoundsOf(level);
    const float middle = (inner.bottom + inner.top) * 0.5f;

    Node inputs = EdgeOf(group, wires, true);
    Node outputs = EdgeOf(group, wires, false);
    PlaceAt(inputs, inner.left - kAside - 2.0f * inputs.half.x, middle + inputs.half.y);
    PlaceAt(outputs, inner.right + kAside, middle + outputs.half.y);
    if (!inputs.rows.empty())
        level.nodes.insert(level.nodes.begin(), std::move(inputs));
    if (!outputs.rows.empty())
        level.nodes.push_back(std::move(outputs));
}

/// Makes a group's inside big enough for all that's on it.
void FitInside(Level& level)
{
    constexpr float kRoom = 1.2f;
    const Rect bounds = BoundsOf(level);
    level.middle = {(bounds.left + bounds.right) * 0.5f, (bounds.bottom + bounds.top) * 0.5f, 0.0f};
    level.width = std::max((bounds.right - bounds.left) * kRoom, kLeastInsideWidth);
    level.height = std::max((bounds.top - bounds.bottom) * kRoom, kLeastInsideHeight);
}

/// Places a level's group in the one it's on, and what crosses its edge.
void PutInGroup(Graph& graph, int index, const std::vector<BlockWire>& wires)
{
    Level& level = graph.levels[static_cast<std::size_t>(index)];
    const std::vector<Node>& around = graph.levels[static_cast<std::size_t>(level.parent)].nodes;
    const auto group = std::ranges::find(around, index, &Node::inside);
    if (group == around.end())
        return;

    level.parentNode = static_cast<int>(group - around.begin());
    AddEdges(level, *group, wires);
    FitInside(level);
}

} // namespace

auto OnLevel(CanvasPlace place) -> Vec3
{
    return {place.x * kUnitsPerCanvasPoint, -place.y * kUnitsPerCanvasPoint, 0.0f};
}

auto OnCanvas(Vec3 onLevel) -> CanvasPlace
{
    return {onLevel.x / kUnitsPerCanvasPoint, -onLevel.y / kUnitsPerCanvasPoint};
}

auto LayOut(SceneBlocks scene) -> Graph
{
    if (scene.levels.empty()) // there's always a scene to be on
        scene.levels.emplace_back();

    Graph graph;
    graph.levels.resize(scene.levels.size());
    for (std::size_t i = 0; i < scene.levels.size(); ++i)
    {
        BlockLevel& read = scene.levels[i];
        Level& level = graph.levels[i];
        level.name = read.name.empty() ? "Scene" : PlainLetters(read.name);
        level.parent = read.parent;
        level.nodes.reserve(read.blocks.size() + 2);
        for (Block& block : read.blocks)
        {
            level.nodes.push_back(NodeOf(std::move(block), graph.settings));
            LiftOffOthers(level.nodes, level.nodes.size() - 1);
        }

        if (level.parent >= 0)
            PutInGroup(graph, static_cast<int>(i), read.wires);
        AddWires(level, read.wires);
    }
    return graph;
}

} // namespace gv::graphview
