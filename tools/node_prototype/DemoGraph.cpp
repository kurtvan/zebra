// Its nodes, sliders and wires. See DemoGraph.hpp.

#include "DemoGraph.hpp"

#include "graphview/Face.hpp"
#include "graphview/Wiring.hpp"
#include "graphview/Words.hpp"

#include <utility>

namespace gv::prototype {

using namespace graphview;

namespace {

/// A node just tall enough for what's on it.
auto MakeNode(std::string title,
              float x,
              float y,
              Screen screen,
              std::vector<Row> rows,
              std::optional<Carries> output) -> Node
{
    Node node{.title = std::move(title),
              .screen = screen,
              .rows = std::move(rows),
              .output = output,
              .outputName = "Out"};

    LayOutRows(node);
    node.centre = {x, y, 0.0f};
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
              .inside = inside,
              .outputName = output == Carries::Object ? "3D object" : "Picture"};
    node.half.x = width * 0.5f;
    node.half.y = node.half.x * kLeastInsideHeight / kLeastInsideWidth;
    return node;
}

/// The groups' own sliders.
void SetGroupSettings(std::vector<Setting>& settings)
{
    settings[kGroupSpeed] = {.name = "Speed", .high = 3.0f, .value = 0.8f};
    settings[kGroupHeight] = {.name = "Height", .high = 2.0f, .value = 1.075f, .amount = 0.175f};
    settings[kGroupHaze] = {.name = "Haze", .value = 0.35f};
    settings[kGroupTilt] = {.name = "Tilt",
                            .low = 5.0f,
                            .high = 85.0f,
                            .value = 32.0f,
                            .isWhole = true};
}

/// What a group passes on moves settings inside that start in the middle, over their whole range:
/// they follow the group's exactly.
auto MakeSettings() -> std::vector<Setting>
{
    std::vector<Setting> settings(kSettingCount);
    settings[kSpeed] = {.name = "Speed", .high = 3.0f, .value = 1.5f};
    settings[kHeight] = {.name = "Height", .high = 2.0f, .value = 1.0f};
    settings[kHaze] = {.name = "Haze", .value = 0.5f};
    settings[kNoiseScale] = {.name = "Scale", .low = 0.3f, .high = 3.0f, .value = 1.0f};
    settings[kOctaves] = {.name = "Count",
                          .low = 1.0f,
                          .high = 7.0f,
                          .value = 5.0f,
                          .isWhole = true};
    settings[kContrast] = {.name = "Contrast", .low = 0.5f, .high = 2.0f, .value = 1.0f};
    settings[kSunTurn] = {.name = "Turn",
                          .low = -180.0f,
                          .high = 180.0f,
                          .value = -40.0f,
                          .amount = 0.25f,
                          .isWhole = true};
    settings[kSunTilt] = {.name = "Tilt",
                          .low = 5.0f,
                          .high = 85.0f,
                          .value = 45.0f,
                          .isWhole = true};
    settings[kCameraHeight] = {.name = "Eye height", .low = 0.3f, .high = 4.0f, .value = 1.6f};
    settings[kLfoRate] = {.name = "Rate", .high = 2.0f, .value = 0.12f};
    settings[kBandLevel] = {.name = "Level", .value = 0.7f};

    SetGroupSettings(settings);
    for (Setting& setting : settings)
        setting.number = NumberText(setting.value, setting.isWhole ? 0 : 2);
    return settings;
}

auto MakeScene() -> Level
{
    using enum Carries;
    Level scene{.name = "Scene 1"};
    scene.nodes = {
        MakeNode("Audio in", -880, 250, Screen::Scope, {}, Audio),
        MakeNode("Band", -540, 250, Screen::Band, {{"Audio", -1, Audio}, {"Level", kBandLevel}},
                 Number),
        MakeNode("Noise", -880, -160, Screen::Noise, {{"Scale", kNoiseScale}}, Field),
        MakeNode("Octaves", -540, -160, Screen::Octaves,
                 {{"Field", -1, Field}, {"Count", kOctaves}}, Field),
        MakeGroup("Landscape", -30, 20, 480, 1, Screen::Picture,
                  {{"Field", -1, Field},
                   {"Speed", kGroupSpeed, Number},
                   {"Height", kGroupHeight, Number},
                   {"Haze", kGroupHaze, Number}},
                  Picture),
        MakeNode("Contrast", 430, 20, Screen::Contrast,
                 {{"Picture", -1, Picture}, {"Contrast", kContrast, Number}}, Picture),
        MakeNode("Viewport", 780, 20, Screen::Picture, {{"Picture", -1, Picture}}, {}),
    };
    scene.wires = {{0, -1, 1, 0}, {1, -1, 4, 2}, {2, -1, 3, 0},
                   {3, -1, 4, 0}, {4, -1, 5, 0}, {5, -1, 6, 0}};
    scene.nodes[1].gives = Gives::Band;
    return scene;
}

auto MakeInsideOfLandscape() -> Level
{
    using enum Carries;
    Level inside{.name = "Landscape", .parent = 0, .parentNode = 4};
    inside.nodes = {
        MakeNode("Landscape", -640, 60, Screen::None,
                 {{"Field", -1, {}, Field},
                  {"Speed", kGroupSpeed, {}, Number},
                  {"Height", kGroupHeight, {}, Number},
                  {"Haze", kGroupHaze, {}, Number}},
                 {}),
        MakeNode("Field ground", -180, 220, Screen::Contours,
                 {{"Field", -1, Field}, {"Height", kHeight, Number}}, Object),
        MakeGroup("Sun", -180, -260, 352, 2, Screen::Picture, {{"Tilt", kGroupTilt, Number}},
                  Object),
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
    inside.nodes[2].showsInside = 2; // the Light
    return inside;
}

auto MakeInsideOfSun() -> Level
{
    using enum Carries;
    Level inside{.name = "Sun", .parent = 1, .parentNode = 2};
    inside.nodes = {
        MakeNode("Sun", -620, -120, Screen::None, {{"Tilt", kGroupTilt, {}, Number}}, {}),
        MakeNode("LFO", -260, 200, Screen::Lfo, {{"Rate", kLfoRate, Number}}, Number),
        MakeNode("Light", 160, 20, Screen::Light,
                 {{"Turn", kSunTurn, Number}, {"Tilt", kSunTilt, Number}}, Object),
        MakeNode("Output", 600, 20, Screen::None, {{"3D object", -1, Object}}, {}),
    };
    inside.wires = {{1, -1, 2, 0}, {0, 0, 2, 1}, {2, -1, 3, 0}};
    inside.nodes[1].gives = Gives::Lfo;
    return inside;
}

} // namespace

auto MakeLandscapeGraph() -> Graph
{
    Graph graph{.levels = {MakeScene(), MakeInsideOfLandscape(), MakeInsideOfSun()},
                .settings = MakeSettings()};
    for (Level& level : graph.levels)
        FitToWires(level);
    return graph;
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

} // namespace gv::prototype
