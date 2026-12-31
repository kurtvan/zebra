// The colours every node type has (NodeDef::colours, model/nodes/NodeColours.hpp), all in one list,
// and a guard: no type has red, green and blue settings that aren't declared as a colour.

#include "NodeTestKit.hpp"

#include "model/Groups.hpp"
#include "model/nodes/NodeColours.hpp"
#include "model/nodes/NodeDef.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cctype>
#include <set>
#include <string>
#include <string_view>
#include <vector>

using namespace gv;
using namespace gv::model;
using Catch::Approx;

namespace {

auto NewNode(NodeType type) -> Node
{
    Node node;
    node.id = "node";
    node.type = type;
    node.params = Def(type).defaults;
    return node;
}

/// The last word of a setting's name, in small letters: "sunRed" is "red".
auto LastWord(std::string_view name) -> std::string
{
    const auto isCapital = [](char c) { return std::isupper(static_cast<unsigned char>(c)) != 0; };
    const auto capital = std::find_if(name.rbegin(), name.rend(), isCapital);
    const size_t start =
        capital != name.rend() ? static_cast<size_t>(name.rend() - capital) - 1 : 0;

    std::string word(name.substr(start));
    std::ranges::transform(word, word.begin(), [](char c) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    });
    return word;
}

/// Whether a setting called this is part of a colour.
auto IsOfAColour(const ParamDef& param) -> bool
{
    constexpr const char* kWords[] = {"red", "green", "blue", "hue"};
    const std::string word = LastWord(param.name);
    return std::ranges::any_of(kWords, [&](const char* each) { return word == each; });
}

/// The settings of `node` its colours are made of.
auto ParamsInColours(const Node& node) -> std::set<int>
{
    std::set<int> params;
    for (const NodeColour& colour : ColoursOf(node))
        params.insert(colour.channels.begin(), colour.channels.end());
    return params;
}

auto Saved(const Node& node) -> nlohmann::json
{
    nlohmann::json object = nlohmann::json::object();
    Def(node.type).write(node, object);
    return object;
}

void CheckSame(const Rgb& a, const Rgb& b)
{
    CHECK(a.red == Approx(b.red).margin(1e-6));
    CHECK(a.green == Approx(b.green).margin(1e-6));
    CHECK(a.blue == Approx(b.blue).margin(1e-6));
}

/// A group round a Material and a Light, that shows these settings.
auto GroupThatShows(std::vector<GroupPort> settings) -> Node
{
    Node group = NewNode(NodeType::Group);
    auto& params = ParamsOf<GroupParams>(group);
    AddNode(*params.inner, NodeType::Material, 0.f, 0.f);
    AddNode(*params.inner, NodeType::Light, 0.f, 0.f);
    params.settings = std::move(settings);
    return group;
}

auto Shown(const char* node, const char* param) -> GroupPort
{
    GroupPort port;
    port.node = node;
    port.param = param;
    return port;
}

} // namespace

TEST_CASE("Node colours: every colour there is", "[node-colours]")
{
    std::vector<std::string> found;
    for (const NodeDef& def : NodeDefs())
    {
        for (const NodeColour& colour : ColoursOf(NewNode(def.type)))
            found.push_back(std::string(def.displayName) + ": " + colour.name);
    }
    std::ranges::sort(found);

    const std::vector<std::string> all = {
        "Camera: background", "Colour key: colour", "Draw field: ramp 1",  "Draw field: ramp 2",
        "Field ground: high", "Field ground: low",  "Field ground: steep", "Light: colour",
        "Material: colour",   "Particles: end",     "Particles: start",    "Raymarch: high",
        "Raymarch: low",      "Raymarch: sky",      "Raymarch: steep",     "Raymarch: sun",
        "Text: colour"};
    CHECK(found == all);
}

TEST_CASE("Node colours: no type has red, green, blue or hue settings outside a colour",
          "[node-colours]")
{
    for (const NodeDef& def : NodeDefs())
    {
        const Node node = NewNode(def.type);
        const std::set<int> inColours = ParamsInColours(node);
        const auto params = ParamsFor(node);

        for (int param = 0; param < static_cast<int>(params.size()); ++param)
        {
            const ParamDef& setting = params[static_cast<size_t>(param)];
            CAPTURE(def.displayName, setting.name);
            CHECK(IsOfAColour(setting) == inColours.contains(param));
        }
    }
}

TEST_CASE("Node colours: each is made of settings from 0 to 1 and says what it colours",
          "[node-colours]")
{
    for (const NodeDef& def : NodeDefs())
    {
        const Node node = NewNode(def.type);
        std::set<std::string> names;

        for (const NodeColour& colour : ColoursOf(node))
        {
            CAPTURE(def.displayName, colour.name);
            CHECK(names.insert(colour.name).second);
            CHECK_FALSE(colour.label.empty());
            CHECK_FALSE(colour.undo.empty());
            CHECK(colour.tooltip.ends_with('.'));

            for (const int channel : colour.channels)
            {
                if (channel < 0)
                    continue;
                CHECK(ParamsFor(node)[static_cast<size_t>(channel)].low == 0.f);
                CHECK(ParamsFor(node)[static_cast<size_t>(channel)].high == 1.f);
            }
            const bool isInSettings = colour.isOnlyHue || colour.channels[2] >= 0;
            CHECK(isInSettings != (colour.inList >= 0));
        }
    }
}

TEST_CASE("Node colours: one that's written reads back, and nothing else changes", "[node-colours]")
{
    const Rgb picked{0.f, 0.5f, 1.f};

    for (const NodeDef& def : NodeDefs())
    {
        const Node before = NewNode(def.type);
        for (const NodeColour& colour : ColoursOf(before))
        {
            CAPTURE(def.displayName, colour.name);
            Node node = before;
            WriteColour(node, colour, picked);
            CheckSame(ReadColour(node, colour), picked);

            for (const NodeColour& other : ColoursOf(before))
            {
                if (other.name != colour.name)
                    CHECK(ReadColour(node, other) == ReadColour(before, other));
            }
            WriteColour(node, colour, ReadColour(before, colour));
            CHECK(Saved(node) == Saved(before));
        }
    }
}

TEST_CASE("Node colours: a Light, a sun, a glow and particles go past white", "[node-colours]")
{
    const auto brightnessOf = [](NodeType type, const char* name) -> std::string {
        const Node node = NewNode(type);
        const auto colour = FindColour(node, name);
        REQUIRE(colour);
        if (colour->brightness < 0)
            return "";
        const ParamDef& param = ParamsFor(node)[static_cast<size_t>(colour->brightness)];
        CHECK(param.high > 1.f);
        return param.name;
    };
    CHECK(brightnessOf(NodeType::Light, "colour") == "brightness");
    CHECK(brightnessOf(NodeType::Material, "colour") == "glow");
    CHECK(brightnessOf(NodeType::Raymarch, "sun") == "sunStrength");
    CHECK(brightnessOf(NodeType::Particles, "start") == "brightness");
    CHECK(brightnessOf(NodeType::Particles, "end") == "brightness");
    CHECK(brightnessOf(NodeType::Camera, "background").empty());
}

TEST_CASE("Node colours: Colour key's is only a hue, and grey leaves it alone", "[node-colours]")
{
    Node node = NewNode(NodeType::ColourKey);
    const auto colour = FindColour(node, "colour");
    REQUIRE(colour);
    CHECK(colour->isOnlyHue);

    WriteColour(node, *colour, {0.2f, 0.2f, 0.6f});
    CHECK(ParamsOf<ColourKeyParams>(node).hue == Approx(2.f / 3.f));

    WriteColour(node, *colour, {0.5f, 0.5f, 0.5f});
    CHECK(ParamsOf<ColourKeyParams>(node).hue == Approx(2.f / 3.f));
}

TEST_CASE("Node colours: Draw field has one for each colour of its ramp", "[node-colours]")
{
    Node node = NewNode(NodeType::DrawField);
    auto& stops = ParamsOf<DrawFieldParams>(node).stops;
    stops = {{0.f, 0.f, 0.f, 0.f}, {0.3f, 0.1f, 0.2f, 0.3f}, {1.f, 1.f, 1.f, 1.f}};

    REQUIRE(ColoursOf(node).size() == 3);
    const auto second = FindColour(node, "ramp 2");
    REQUIRE(second);
    CHECK(second->label == "Colour 2");

    WriteColour(node, *second, {1.f, 0.f, 0.f});
    CHECK(stops[1] == ColourStop{0.3f, 1.f, 0.f, 0.f});

    stops.pop_back();
    CHECK_FALSE(FindColour(node, "ramp 3"));
}

TEST_CASE("Node colours: a wired channel keeps its setting", "[node-colours]")
{
    test::NodeScene scene;
    const std::string light = scene.Add(NodeType::Light);
    const std::string lfo = scene.Add(NodeType::Lfo);
    const Node& node = scene.Node(light);
    const auto colour = FindColour(node, "colour");
    REQUIRE(colour);
    CHECK(UnwiredChannels(scene.Graph(), node, *colour) == kEveryChannel);

    REQUIRE(Connect(scene.Graph(), lfo, light, ParamInput(node, ParamIndex(node, "green"))));
    const Channels unwired = UnwiredChannels(scene.Graph(), scene.Node(light), *colour);
    CHECK(unwired == Channels{true, false, true});

    WriteColour(scene.Node(light), *colour, {0.1f, 0.2f, 0.3f}, unwired);
    CheckSame(ReadColour(scene.Node(light), *colour), {0.1f, 1.f, 0.3f});
}

TEST_CASE("Node colours: a group has the colours it shows whole", "[node-colours]")
{
    Node group = GroupThatShows({Shown("light-1", "brightness"), Shown("light-1", "blue"),
                                 Shown("light-1", "red"), Shown("light-1", "green"),
                                 Shown("material-1", "red")});
    const auto colours = ColoursOf(group);

    REQUIRE(colours.size() == 1); // the Material's isn't: only its red is there
    CHECK(colours[0].channels == std::array{2, 3, 1});
    CHECK(colours[0].brightness == 0);
    CHECK(colours[0].label == "Sun light colour");

    WriteColour(group, colours[0], {0.1f, 0.2f, 0.3f});
    const auto& light = ParamsOf<LightParams>(*ParamsOf<GroupParams>(group).inner->Find("light-1"));
    CHECK(light.red == 0.1f);
    CHECK(light.green == 0.2f);
    CHECK(light.blue == 0.3f);
}

TEST_CASE("Node colours: two alike in a group have names of their own", "[node-colours]")
{
    Node group = NewNode(NodeType::Group);
    auto& params = ParamsOf<GroupParams>(group);
    for (const char* material : {"material-1", "material-2"})
    {
        AddNode(*params.inner, NodeType::Material, 0.f, 0.f);
        for (const char* channel : {"red", "green", "blue"})
            params.settings.push_back(Shown(material, channel));
    }
    const auto colours = ColoursOf(group);

    REQUIRE(colours.size() == 2);
    CHECK(colours[0].label == "Material colour");
    CHECK(colours[1].label == "Material colour 2");
    CHECK(colours[0].name != colours[1].name);
}

TEST_CASE("Node colours: a scene's are listed once each, also those in its groups",
          "[node-colours]")
{
    test::NodeScene scene;
    const auto addLight = [](Graph& graph, const Rgb& colour) {
        Node& light = *graph.Find(AddNode(graph, NodeType::Light, 0.f, 0.f));
        WriteColour(light, *FindColour(light, "colour"), colour);
    };
    addLight(scene.Graph(), {1.f, 0.f, 0.f});
    addLight(scene.Graph(), {1.f, 0.f, 0.f});
    addLight(scene.Graph(), {0.f, 1.f, 0.f});
    scene.Add(NodeType::ColourKey); // only a hue
    scene.Add(NodeType::Group,
              [&](Node& group) { addLight(*ParamsOf<GroupParams>(group).inner, {0.f, 0.f, 1.f}); });

    const std::vector<Rgb> all{{1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, {0.f, 0.f, 1.f}};
    CHECK(ColoursInScene(scene.Graph(), 24) == all);
    CHECK(ColoursInScene(scene.Graph(), 2) == std::vector<Rgb>{all[0], all[1]});
}
