// The demo graph, and where things sit on a node's face. See Graph.hpp.

#include "Graph.hpp"

#include <algorithm>

namespace gv::prototype {

namespace {

constexpr float kMargin = 28.0f;
constexpr float kTitleRoom = 60.0f;
constexpr float kScreenHeight = 96.0f;
constexpr float kNameRow = 33.0f;
constexpr float kSliderRow = 44.0f;
constexpr float kPinOut = 3.0f;
constexpr float kPinForward = 14.0f; // towards the viewer, so the body doesn't hide it
constexpr double kBeatsPerSecond = 124.0 / 60.0;

/// Room at the sides of what's on the face. A group has a line inside its edge to stay clear of.
auto MarginOf(const Node& node) -> float
{
    return node.IsGroup() ? kGroupRim + 14.0f : kMargin;
}

auto TopOf(const Node& node) -> float
{
    return node.half.y - (node.IsGroup() ? 12.0f : 0.0f);
}

auto RowHeight(const Row& row) -> float
{
    return row.setting >= 0 ? kSliderRow : kNameRow;
}

/// A node just tall enough for what's on it.
auto MakeNode(std::string title,
              float x,
              float y,
              Screen screen,
              std::vector<Row> rows,
              std::optional<Carries> output) -> Node
{
    Node node{.title = std::move(title),
              .centre = {x, y, 0.0f},
              .screen = screen,
              .rows = std::move(rows),
              .output = output};

    float height = kTitleRoom + 16.0f;
    if (screen != Screen::None)
        height += kScreenHeight + 14.0f;
    for (const Row& row : node.rows)
        height += RowHeight(row);

    node.half.y = height * 0.5f;
    return node;
}

/// A group, whose face has the shape of its inside.
auto MakeGroup(std::string title,
               float x,
               float y,
               float width,
               int inside,
               Screen screen,
               std::vector<Row> rows,
               Carries output) -> Node
{
    Node node{.title = std::move(title),
              .centre = {x, y, 0.0f},
              .screen = screen,
              .rows = std::move(rows),
              .output = output,
              .inside = inside};
    node.half.x = node.halfWidth = width * 0.5f;
    node.half.y = node.half.x * kInsideHeight / kInsideWidth;
    return node;
}

auto MakeSettings() -> std::vector<Setting>
{
    std::vector<Setting> settings(kSettingCount);
    settings[kSpeed] = {.name = "Speed", .high = 3.0f, .value = 0.8f};
    settings[kHeight] = {.name = "Height", .high = 2.0f, .value = 0.9f, .swing = 0.35f};
    settings[kHaze] = {.name = "Haze", .value = 0.35f};
    settings[kNoiseScale] = {.name = "Scale", .low = 0.3f, .high = 3.0f, .value = 1.0f};
    settings[kOctaves] = {.name = "Count", .low = 1.0f, .high = 7.0f, .value = 5.0f, .decimals = 0};
    settings[kContrast] = {.name = "Contrast", .low = 0.5f, .high = 2.0f, .value = 1.0f};
    settings[kSunTurn] = {.name = "Turn",
                          .low = -180.0f,
                          .high = 180.0f,
                          .value = -40.0f,
                          .swing = 90.0f,
                          .decimals = 0};
    settings[kSunTilt] = {.name = "Tilt",
                          .low = 5.0f,
                          .high = 85.0f,
                          .value = 32.0f,
                          .decimals = 0};
    settings[kCameraHeight] = {.name = "Eye height", .low = 0.3f, .high = 4.0f, .value = 1.6f};
    settings[kLfoRate] = {.name = "Rate", .high = 2.0f, .value = 0.12f};
    settings[kBandLevel] = {.name = "Level", .value = 0.7f};
    return settings;
}

auto MakeScene() -> Level
{
    using enum Carries;
    Level scene{.name = "Scene 1"};
    scene.nodes = {
        MakeNode("Audio in", -880, 250, Screen::Waveform, {}, Audio),
        MakeNode("Band", -540, 250, Screen::Bars, {{"Audio", -1, Audio}, {"Level", kBandLevel}},
                 Number),
        MakeNode("Noise", -880, -160, Screen::Noise, {{"Scale", kNoiseScale}}, Field),
        MakeNode("Octaves", -540, -160, Screen::Octaves,
                 {{"Field", -1, Field}, {"Count", kOctaves}}, Field),
        MakeGroup("Landscape", -30, 20, 480, 1, Screen::Picture,
                  {{"Field", -1, Field},
                   {"Speed", kSpeed, Number},
                   {"Height", kHeight, Number},
                   {"Haze", kHaze, Number}},
                  Picture),
        MakeNode("Contrast", 430, 20, Screen::None,
                 {{"Picture", -1, Picture}, {"Contrast", kContrast, Number}}, Picture),
        MakeNode("Viewport", 780, 20, Screen::Picture, {{"Picture", -1, Picture}}, {}),
    };
    scene.wires = {{0, -1, 1, 0}, {1, -1, 4, 2}, {2, -1, 3, 0},
                   {3, -1, 4, 0}, {4, -1, 5, 0}, {5, -1, 6, 0}};
    return scene;
}

auto MakeInsideOfLandscape() -> Level
{
    using enum Carries;
    Level inside{.name = "Landscape", .parent = 0, .parentNode = 4};
    inside.nodes = {
        MakeNode("Landscape", -640, 60, Screen::None,
                 {{"Field", -1, {}, Field},
                  {"Speed", kSpeed, {}, Number},
                  {"Height", kHeight, {}, Number},
                  {"Haze", kHaze, {}, Number}},
                 {}),
        MakeNode("Field ground", -180, 220, Screen::Contours,
                 {{"Field", -1, Field}, {"Height", kHeight, Number}}, Object),
        MakeGroup("Sun", -180, -260, 352, 2, Screen::Sun, {{"Tilt", kSunTilt, Number}}, Object),
        MakeNode("Camera", 260, 0, Screen::None,
                 {{"Object 1", -1, Object},
                  {"Object 2", -1, Object},
                  {"Speed", kSpeed, Number},
                  {"Eye height", kCameraHeight, Number},
                  {"Haze", kHaze, Number}},
                 Picture),
        MakeNode("Output", 660, 60, Screen::Picture, {{"Picture", -1, Picture}}, {}),
    };
    inside.wires = {{0, 0, 1, 0},  {0, 2, 1, 1},  {0, 1, 3, 2}, {0, 3, 3, 4},
                    {1, -1, 3, 0}, {2, -1, 3, 1}, {3, -1, 4, 0}};
    return inside;
}

auto MakeInsideOfSun() -> Level
{
    using enum Carries;
    Level inside{.name = "Sun", .parent = 1, .parentNode = 2};
    inside.nodes = {
        MakeNode("Sun", -620, -120, Screen::None, {{"Tilt", kSunTilt, {}, Number}}, {}),
        MakeNode("LFO", -260, 200, Screen::Sine, {{"Rate", kLfoRate, Number}}, Number),
        MakeNode("Light", 160, 20, Screen::Sun,
                 {{"Turn", kSunTurn, Number}, {"Tilt", kSunTilt, Number}}, Object),
        MakeNode("Output", 600, 20, Screen::None, {{"3D object", -1, Object}}, {}),
    };
    inside.wires = {{1, -1, 2, 0}, {0, 0, 2, 1}, {2, -1, 3, 0}};
    return inside;
}

} // namespace

auto MakeLandscapeGraph() -> Graph
{
    return {.levels = {MakeScene(), MakeInsideOfLandscape(), MakeInsideOfSun()},
            .settings = MakeSettings()};
}

void TurnNodes(Level& level, Side side)
{
    const bool isSideways = side == Side::Inputs || side == Side::Outputs;
    for (Node& node : level.nodes)
    {
        node.side = side;
        node.half.x = isSideways ? kHalfThickness : node.halfWidth;
        node.half.z = isSideways ? kHalfWidth : kHalfThickness;
        node.turn = node.tip = node.lift = 0.0f;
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
        scene.nodes.push_back(MakeNode(
            "Math", x, y, Screen::None,
            {{"A", -1, Carries::Number}, {"B", kBandLevel, Carries::Number}}, Carries::Number));
        if (i % kColumns != 0)
            scene.wires.push_back({first + i - 1, -1, first + i, 0});
    }
}

auto BeatAt(double seconds) -> float
{
    const double beats = seconds * kBeatsPerSecond;
    const double since = beats - std::floor(beats);
    return static_cast<float>(std::pow(1.0 - since, 2.5));
}

auto LfoAt(const Graph& graph, double seconds) -> float
{
    const double rate = graph.settings[kLfoRate].value;
    return static_cast<float>(0.5 + 0.5 * std::sin(seconds * rate * 6.283185307));
}

void MoveSettings(Graph& graph, double seconds)
{
    for (Setting& setting : graph.settings)
        setting.now = setting.value;

    const auto move = [&](SettingPlace place, float signal) {
        Setting& setting = graph.settings[place];
        setting.now = std::clamp(setting.value + signal * setting.swing, setting.low, setting.high);
    };
    move(kHeight, BeatAt(seconds) * graph.settings[kBandLevel].value);
    move(kSunTurn, LfoAt(graph, seconds) - 0.5f);
}

auto TitleAt(const Node& node) -> Vec3
{
    return {-node.half.x + MarginOf(node), TopOf(node) - 42.0f, node.half.z};
}

auto ScreenOf(const Node& node) -> Rect
{
    const float right = node.half.x - MarginOf(node);
    const float top = TopOf(node) - kTitleRoom;
    if (node.IsGroup())
        return {node.half.x * 0.12f, -node.half.y + MarginOf(node), right,
                node.half.y - MarginOf(node)};

    return {-right, top - kScreenHeight, right, top};
}

auto RowTop(const Node& node, int row) -> float
{
    float top = TopOf(node) - kTitleRoom;
    if (node.screen != Screen::None && !node.IsGroup())
        top -= kScreenHeight + 14.0f;

    for (int i = 0; i < row; ++i)
        top -= RowHeight(node.rows[static_cast<std::size_t>(i)]);
    return top;
}

auto GrooveOf(const Node& node, int row) -> Rect
{
    const float height = RowTop(node, row) - 30.0f;
    const float left = -node.half.x + MarginOf(node) + 6.0f;
    const float right = node.IsGroup() ? 0.0f : node.half.x - kMargin - 6.0f;
    return {left, height, right, height};
}

auto InputPin(const Node& node, int row) -> Vec3
{
    return {-node.half.x - kPinOut, RowTop(node, row) - 13.0f, kPinForward};
}

auto OutputPin(const Node& node, int row) -> Vec3
{
    const float height = row < 0 ? node.half.y - 38.0f : RowTop(node, row) - 13.0f;
    return {node.half.x + kPinOut, height, kPinForward};
}

auto SliderUnder(const Node& node, Vec3 point) -> int
{
    constexpr float kReach = 12.0f;
    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        if (node.rows[static_cast<std::size_t>(row)].setting < 0)
            continue;

        const Rect groove = GrooveOf(node, row);
        const bool isBeside = std::abs(point.y - groove.top) < kReach;
        const bool isAlong = point.x > groove.left - kReach && point.x < groove.right + kReach;
        if (isBeside && isAlong)
            return row;
    }
    return -1;
}

auto ValueAt(const Node& node, int row, const Setting& setting, float x) -> float
{
    const Rect groove = GrooveOf(node, row);
    const float share = std::clamp((x - groove.left) / (groove.right - groove.left), 0.0f, 1.0f);
    return Mix(setting.low, setting.high, share);
}

auto ShareOf(const Setting& setting, float value) -> float
{
    return (value - setting.low) / (setting.high - setting.low);
}

auto WireCarries(const Level& level, const Wire& wire) -> Carries
{
    const Node& to = level.nodes[static_cast<std::size_t>(wire.to)];
    return *to.rows[static_cast<std::size_t>(wire.toRow)].input;
}

} // namespace gv::prototype
