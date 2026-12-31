// A colour as one row with a swatch, on every node type that has one (app/nodes/ColourRow.hpp).

#include "nodes/drawn_node.hpp"

#include "app/nodes/ColourRow.hpp"
#include "model/nodes/NodeColours.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

using namespace gv;
using namespace gv::model;
using app::Control;

namespace {

constexpr const char* kOpenUp = "Click to show what it's made of, to wire a part of it.";
constexpr const char* kClose = "Click to hide what it's made of.";

/// How many of `controls` are sliders of a part of a colour, by the name of the setting.
auto PartsOfColours(const Node& node, const std::vector<Control>& controls) -> int
{
    int parts = 0;
    for (const NodeColour& colour : ColoursOf(node))
    {
        parts += static_cast<int>(std::ranges::count_if(controls, [&](const Control& control) {
            return control.param >= 0 &&
                   std::ranges::find(colour.channels, control.param) != colour.channels.end();
        }));
    }
    return parts;
}

} // namespace

TEST_CASE(
    "Colour rows: every colour of every type is one row, and its parts show once it's opened up",
    "[colour-row]")
{
    for (const NodeDef& def : NodeDefs())
    {
        CAPTURE(def.displayName);
        test::NodeScene scene;
        const std::string id = def.type == NodeType::Viewport ? "viewport" : scene.Add(def.type);
        test::FakeNodeContext context(scene);
        context.showsColourRows = true;
        context.everyFoldOpen = true; // as in the Node settings pane
        const Node& node = scene.Node(id);

        int rows = 0, parts = 0;
        for (const NodeColour& colour : ColoursOf(node))
        {
            if (colour.inList >= 0)
                continue;
            ++rows;
            parts += colour.isOnlyHue ? 1 : 3;
            context.openFolds.insert(id + ":" + colour.label);
        }
        const auto opened = app::NodeControls(node, context);
        CHECK(std::ranges::count(opened, Control::Kind::Colour, &Control::kind) == rows);
        CHECK(PartsOfColours(node, opened) == parts);

        context.openFolds.clear();
        const auto closed = app::NodeControls(node, context);
        CHECK(std::ranges::count(closed, Control::Kind::Colour, &Control::kind) == rows);
        CHECK(PartsOfColours(node, closed) == 0);
        CHECK(static_cast<int>(opened.size() - closed.size()) == parts);
    }
}

TEST_CASE("Colour rows: a click on the name opens it up, and another closes it", "[colour-row]")
{
    test::DrawnNode light(test::SceneWith(NodeType::Light));
    const size_t pins = light.Context().paramPins.size();

    light.Click(light.On(kOpenUp, 0.5f, 0.5f));
    CHECK(light.Has("How much red is in its colour."));

    light.Click(light.On(kClose, 0.5f, 0.5f));
    CHECK_FALSE(light.Has("How much red is in its colour."));
    CHECK(light.show.Steps() == 0); // it's no edit of the show
    CHECK(light.Context().paramPins.size() > pins);
}

TEST_CASE("Colour rows: so does a click on the swatch", "[colour-row]")
{
    test::DrawnNode light(test::SceneWith(NodeType::Light));
    light.Click(light.On(FindColour(light.Now(), "colour")->tooltip, 0.5f, 0.5f));
    CHECK(light.Has("How much red is in its colour."));
}

TEST_CASE("Colour rows: a wired part keeps its slider and pin, and a wire can open the row up",
          "[colour-row]")
{
    test::DrawnNode light(test::WiredLight({"green"}));

    CHECK(light.Has("How much green is in its colour."));
    CHECK_FALSE(light.Has("How much red is in its colour."));
    CHECK(std::ranges::count(light.Context().closedFoldRows, light.node + ":Colour") > 0);
}

TEST_CASE("Colour rows: under a heading, a colour counts as one changed setting", "[colour-row]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Camera);
    WriteColour(scene.Node(id), *FindColour(scene.Node(id), "background"), {0.1f, 0.2f, 0.3f});
    test::FakeNodeContext context(scene);
    context.showsColourRows = true;

    const auto controls = app::NodeControls(scene.Node(id), context);
    const auto heading = std::ranges::find_if(controls, [](const Control& control) {
        return control.kind == Control::Kind::Fold && std::string(control.label) == "Background";
    });
    REQUIRE(heading != controls.end());
    CHECK(heading->changed == 1);
    CHECK(std::ranges::count(controls, Control::Kind::Colour, &Control::kind) == 0);
}

TEST_CASE("Colour rows: the swatch shows the colour as its wires move it", "[colour-row]")
{
    test::DrawnNode light(test::WiredLight({"green"}));
    const NodeColour colour = *FindColour(light.Now(), "colour");

    light.Context().signals["lfo-1"] = 0.25f;
    CHECK(app::nodes::ColourNow(light.Now(), colour, light.Context()) == Rgb{1.f, 0.75f, 1.f});
    CHECK(light.Colour() == Rgb{1.f, 1.f, 1.f}); // the setting stays
}
