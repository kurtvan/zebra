// Its blocks and wires, laid out as a real scene's are. See DemoGraph.hpp.

#include "DemoGraph.hpp"

#include "graphview/Face.hpp"
#include "graphview/Figures.hpp"
#include "graphview/LayOut.hpp"
#include "graphview/Places.hpp"
#include "graphview/Signals.hpp"
#include "graphview/Wiring.hpp"
#include "graphview/Words.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace gv::prototype {

using namespace graphview;

namespace {

constexpr int kLightPlace = 2; // among the nodes in Sun: what comes in is first
constexpr float kGroupWidth = 480.0f;
constexpr float kInnerGroupWidth = 352.0f;

/// A block with its top left corner there, in the graph's units.
auto MakeBlock(std::string title, float left, float top, Screen screen, std::vector<BlockRow> rows)
    -> Block
{
    return {.id = title,
            .title = std::move(title),
            .x = left / kUnitsPerCanvasPoint,
            .y = -top / kUnitsPerCanvasPoint,
            .rows = std::move(rows),
            .screen = screen,
            .picture = screen == Screen::Picture ? kLandscapePicture : ""};
}

auto Input(std::string name, Carries carries) -> BlockRow
{
    return {.kind = BlockRow::Kind::Input, .name = name, .pin = BlockPin{name, carries}};
}

auto Output(Carries carries, std::string name = "Out") -> BlockRow
{
    return {.kind = BlockRow::Kind::Output, .name = name, .pin = BlockPin{"out", carries}};
}

struct Range {
    float low{0.0f}, high{1.0f};
    bool isWhole{false};
    std::optional<float> amount{}; //!< For its wire, if that isn't the whole range.
};

/// A slider with no input.
auto Knob(std::string name, float value, const Range& range = {}) -> BlockRow
{
    BlockSetting setting{.value = value,
                         .low = range.low,
                         .high = range.high,
                         .isWhole = range.isWhole,
                         .number = NumberText(value, range.isWhole ? 0 : 2),
                         .amount = range.amount};
    return {.kind = BlockRow::Kind::Slider,
            .id = name,
            .name = name,
            .setting = std::move(setting)};
}

/// A slider that a Number can move.
auto Slider(std::string name, float value, const Range& range = {}) -> BlockRow
{
    BlockRow row = Knob(name, value, range);
    row.pin = BlockPin{name, Carries::Number};
    return row;
}

auto MakeScene() -> BlockLevel
{
    using enum Carries;
    Block landscape = MakeBlock(
        "Landscape", -270.0f, 170.0f, Screen::Picture,
        {Output(Picture, "Picture"), Input("Field", Field), Slider("Speed", 0.8f, {.high = 3.0f}),
         Slider("Height", 1.075f, {.high = 2.0f, .amount = 0.175f}), Slider("Haze", 0.35f)});
    landscape.inside = 1;
    landscape.width = kGroupWidth;

    BlockLevel scene{.name = "Scene 1"};
    scene.blocks = {
        MakeBlock("Audio in", -1000.0f, 343.0f, Screen::Scope, {Output(Audio)}),
        MakeBlock("Band", -660.0f, 381.5f, Screen::Band,
                  {Output(Number), Input("Audio", Audio), Knob("Level", 0.7f)}),
        MakeBlock("Noise", -1000.0f, -45.0f, Screen::None,
                  {Output(Field), Knob("Scale", 1.0f, {.low = 0.3f, .high = 3.0f})}),
        MakeBlock("Octaves", -660.0f, -28.5f, Screen::None,
                  {Output(Field), Input("Field", Field),
                   Knob("Count", 5.0f, {.low = 1.0f, .high = 7.0f, .isWhole = true})}),
        landscape,
        MakeBlock("Contrast", 310.0f, 151.5f, Screen::None,
                  {Output(Picture), Input("Picture", Picture),
                   Slider("Contrast", 1.0f, {.low = 0.5f, .high = 2.0f})}),
        MakeBlock("Viewport", 660.0f, 129.5f, Screen::Picture, {Input("Picture", Picture)}),
    };
    scene.wires = {{{"Audio in", "out"}, {"Band", "Audio"}},
                   {{"Band", "out"}, {"Landscape", "Height"}},
                   {{"Noise", "out"}, {"Octaves", "Field"}},
                   {{"Octaves", "out"}, {"Landscape", "Field"}},
                   {{"Landscape", "out"}, {"Contrast", "Picture"}},
                   {{"Contrast", "out"}, {"Viewport", "Picture"}}};
    return scene;
}

/// What the group passes on moves settings in here that start in the middle, over their whole
/// range: they follow the group's exactly.
auto MakeInsideOfLandscape() -> BlockLevel
{
    using enum Carries;
    Block sun = MakeBlock("Sun", -356.0f, -150.0f, Screen::Picture,
                          {Output(Object, "3D object"),
                           Slider("Tilt", 32.0f, {.low = 5.0f, .high = 85.0f, .isWhole = true})});
    sun.inside = 2;
    sun.width = kInnerGroupWidth;

    BlockLevel inside{.path = {"Landscape"}, .name = "Landscape", .parent = 0};
    inside.blocks = {
        MakeBlock("Field ground", -300.0f, 351.5f, Screen::None,
                  {Output(Object), Input("Field", Field), Slider("Height", 1.0f, {.high = 2.0f})}),
        sun,
        MakeBlock("Camera", 140.0f, 137.0f, Screen::None,
                  {Output(Picture), Input("Object 1", Object), Input("Object 2", Object),
                   Slider("Speed", 1.5f, {.high = 3.0f}),
                   Slider("Eye height", 1.6f, {.low = 0.3f, .high = 4.0f}), Slider("Haze", 0.5f)}),
    };
    inside.wires = {{{"", "Field"}, {"Field ground", "Field"}},
                    {{"", "Height"}, {"Field ground", "Height"}},
                    {{"", "Speed"}, {"Camera", "Speed"}},
                    {{"", "Haze"}, {"Camera", "Haze"}},
                    {{"Field ground", "out"}, {"Camera", "Object 1"}},
                    {{"Sun", "out"}, {"Camera", "Object 2"}},
                    {{"Camera", "out"}, {"", "out"}}};
    return inside;
}

auto MakeInsideOfSun() -> BlockLevel
{
    using enum Carries;
    BlockLevel inside{.path = {"Landscape", "Sun"}, .name = "Sun", .parent = 1};
    inside.blocks = {
        MakeBlock("LFO", -380.0f, 315.0f, Screen::Lfo,
                  {Output(Number), Slider("Rate", 0.12f, {.high = 2.0f})}),
        MakeBlock("Light", 40.0f, 157.0f, Screen::Light,
                  {Output(Object),
                   Slider("Turn", -40.0f,
                          {.low = -180.0f, .high = 180.0f, .isWhole = true, .amount = 0.25f}),
                   Slider("Tilt", 45.0f, {.low = 5.0f, .high = 85.0f, .isWhole = true})}),
    };
    inside.wires = {{{"LFO", "out"}, {"Light", "Turn"}},
                    {{"", "Tilt"}, {"Light", "Tilt"}},
                    {{"Light", "out"}, {"", "out"}}};
    return inside;
}

/// The node with this id, on a level that has it.
auto NodeCalled(Level& level, const char* id) -> Node&
{
    return *std::ranges::find(level.nodes, id, &Node::id);
}

/// The slider with this name, on the level it says. Null: there's none.
auto FindSetting(Graph& graph, const SliderName& name) -> Setting*
{
    for (std::size_t level = 0; level < graph.levels.size(); ++level)
    {
        const std::vector<Node>& nodes = graph.levels[level].nodes;
        for (std::size_t i = 0; i < nodes.size(); ++i)
        {
            const bool isIt =
                NameOf(graph, Picked{static_cast<int>(level), static_cast<int>(i)}) == name.node;
            const auto row = std::ranges::find(nodes[i].rows, name.row, &Row::id);
            if (isIt && row != nodes[i].rows.end() && row->setting >= 0)
                return &graph.settings[static_cast<std::size_t>(row->setting)];
        }
    }
    return nullptr;
}

/// The level and the pin with this name.
auto FindPin(const Graph& graph, const PinName& name) -> std::pair<int, Pin>
{
    for (int level = 0; level < static_cast<int>(graph.levels.size()); ++level)
    {
        const Level& on = graph.levels[static_cast<std::size_t>(level)];
        for (int node = 0; node < static_cast<int>(on.nodes.size()); ++node)
            for (const Pin& pin : PinsOf(on, node))
                if (NameOf(graph, level, pin) == name)
                    return {level, pin};
    }
    return {};
}

/// Puts what's wired to `one` in `to`, if that will have it: a new wire from it, or the one in it.
void Rewire(Graph& graph, const PinName& one, const std::optional<PinName>& to)
{
    const auto [place, pin] = FindPin(graph, one);
    Level& level = graph.levels[static_cast<std::size_t>(place)];
    const WireInHand held = TakeWire(level, place, pin);
    const std::optional<Pin> end = to ? std::optional(FindPin(graph, *to).second) : std::nullopt;
    if (end && !CanTake(level, held, *end))
        return;

    if (held.lifted >= 0)
        Unplug(level, held.lifted);
    if (end)
        Connect(level, held.fixed, *end);
}

void MoveNodesOf(Graph& graph, const MoveWish& wish)
{
    for (std::size_t level = 0; level < graph.levels.size(); ++level)
    {
        std::vector<Node>& nodes = graph.levels[level].nodes;
        for (std::size_t i = 0; i < nodes.size(); ++i)
        {
            const Picked here{static_cast<int>(level), static_cast<int>(i)};
            const bool isMoved =
                std::ranges::find(wish.nodes, NameOf(graph, here)) != wish.nodes.end();
            if (isMoved)
                nodes[i].centre = nodes[i].centre + OnLevel({wish.across, wish.down});
        }
    }
}

} // namespace

void SetShare(Setting& setting, bool isAmount, float share)
{
    if (isAmount)
    {
        setting.amount = Mix(-1.0f, 1.0f, share);
        return;
    }

    const float value = Mix(setting.low, setting.high, share);
    setting.value = setting.isWhole ? std::round(value) : value;
    setting.number = NumberText(setting.value, setting.isWhole ? 0 : 2);
}

void CarryOut(Graph& graph, Hands& hands)
{
    for (const Wish& wish : hands.TakeWishes())
    {
        const auto* slide = std::get_if<SlideWish>(&wish);
        Setting* setting = slide != nullptr ? FindSetting(graph, slide->slider) : nullptr;
        if (setting != nullptr)
            SetShare(*setting, slide->slider.isAmount, slide->share);
        if (const auto* connect = std::get_if<ConnectWish>(&wish))
            Rewire(graph, connect->from, connect->to);
        if (const auto* rewire = std::get_if<RewireWish>(&wish))
            Rewire(graph, rewire->was, rewire->to);
        if (const auto* move = std::get_if<MoveWish>(&wish))
            MoveNodesOf(graph, *move);
    }

    hands.SetTakers([&](const Pin& pin) {
        const WireInHand& wire = *hands.WireHeld();
        return CanTake(graph.levels[static_cast<std::size_t>(wire.level)], wire, pin);
    });
}

auto MakeLandscapeGraph() -> Graph
{
    Graph graph = LayOut({{MakeScene(), MakeInsideOfLandscape(), MakeInsideOfSun()}});

    // What only this program makes up: the numbers, and what the groups' screens show.
    Level& landscape = graph.levels[1];
    NodeCalled(graph.levels[0], "Band").gives = Gives::Band;
    NodeCalled(graph.levels[2], "LFO").gives = Gives::Lfo;
    NodeCalled(landscape, "Sun").showsInside = kLightPlace;
    Node& output = NodeCalled(landscape, kOutputsNode);
    output.screen = Screen::Picture;
    output.picture = kLandscapePicture;

    for (Level& level : graph.levels)
        FitToWires(level);
    return graph;
}

void RecordDemoSamples(Graph& graph)
{
    constexpr double kApart = 1.0 / 60.0;
    for (Level& level : graph.levels)
        for (Node& node : level.nodes)
        {
            const bool isSound = node.screen == Screen::Scope || node.screen == Screen::Band;
            if (!isSound && node.screen != Screen::Lfo)
                continue;

            const double rate = node.screen == Screen::Lfo ? SliderNow(graph, node, 0) : 0.0f;
            node.samples.resize(kSamplesAcross);
            for (int ago = 0; ago < kSamplesAcross; ++ago)
            {
                const double then = ago * kApart;
                const double turns = graph.lfoTurns - then * rate;
                const float wave = static_cast<float>(0.5 + 0.5 * std::sin(turns * 6.283185307));
                const float beat = 0.15f + 0.75f * BeatAt(std::max(graph.seconds - then, 0.0));
                node.samples[static_cast<std::size_t>(kSamplesAcross - 1 - ago)] =
                    isSound ? beat : wave;
            }
        }
}

void AddExtraNodes(Graph& graph, int count)
{
    constexpr int kColumns = 24;
    Level& scene = graph.levels.front();
    const int first = static_cast<int>(scene.nodes.size());

    for (int i = 0; i < count; ++i)
    {
        const float x = (static_cast<float>(i % kColumns) - kColumns * 0.5f) * 330.0f;
        const float y = -620.0f - static_cast<float>(i / kColumns) * 250.0f;
        scene.nodes.push_back(
            {.title = "Math",
             .centre = {x, y, 0.0f},
             .rows = {{"A", -1, Carries::Number}, {"B", kBandLevel, Carries::Number}},
             .output = Carries::Number});
        LayOutRows(scene.nodes.back());
        if (i % kColumns != 0)
            scene.wires.push_back({first + i - 1, -1, first + i, 0});
    }
}

} // namespace gv::prototype
