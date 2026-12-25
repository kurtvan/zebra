// The Place picture node: model/nodes/PlacePictureNode.cpp, app/nodes/PlacePictureNode.cpp. Its
// maths: tests/model/test_picture_placement.cpp; what it draws: tests/gl/test_place_picture_gl.cpp.

#include "nodes/NodeTestKit.hpp"

#include "engine/RenderPlan.hpp"
#include "model/PerformanceJson.hpp"
#include "model/WebExport.hpp"

using namespace gv;
using model::NodeType;
using model::PlacePictureParams;

namespace {

auto Params(model::Node& node) -> PlacePictureParams&
{
    return model::ParamsOf<PlacePictureParams>(node);
}

/// A scene with a node of `source` through a Place picture into the viewport.
struct PlaceScene {
    explicit PlaceScene(NodeType source = NodeType::VideoSource)
    {
        input = scene.Add(source);
        id = scene.Add(NodeType::PlacePicture);
        model::Connect(scene.Graph(), input, id, 0);
        model::Connect(scene.Graph(), id, "viewport", 0);
    }

    auto Steps() -> std::vector<engine::VideoStep>
    {
        return engine::CompileProgram(scene.Graph()).picture->steps;
    }

    test::NodeScene scene;
    std::string input;
    std::string id;
};

} // namespace

TEST_CASE("place picture: a picture in, a picture out, every setting with a wire's input",
          "[node:place]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::PlacePicture));
    CHECK(node.id == "place-1");
    CHECK(model::ParamInput(node, 0) == 1); // after its picture
    CHECK(model::OutputKind(node) == model::PortKind::Picture);
    CHECK(model::ParamsFor(node).size() == 15);
    CHECK(model::ChangesPicture(NodeType::PlacePicture));
    CHECK_FALSE(model::MakesOwnPicture(node));
}

TEST_CASE("place picture: saved with every setting, and read back", "[node:place]")
{
    PlaceScene place;
    auto& node = place.scene.Node(place.id);
    CHECK(test::RoundTrip(node) == node);

    Params(node) = {.fit = model::PlaceFit::Fill,
                    .alignX = model::PlaceAlign::High,
                    .alignY = model::PlaceAlign::Low,
                    .moveX = -0.25f,
                    .moveY = 0.5f,
                    .scale = 0.375f,
                    .width = 2.0f,
                    .height = 0.5f,
                    .angle = -12.5f,
                    .pivotX = 0.25f,
                    .pivotY = -0.5f,
                    .cropLeft = 0.125f,
                    .cropRight = 0.25f,
                    .cropTop = 0.0625f,
                    .cropBottom = 0.5f};
    CHECK(test::RoundTrip(node) == node);

    const auto loaded =
        model::ParsePerformance(model::SerializePerformance(place.scene.performance));
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes.at(0).graph == place.scene.Graph());

    auto [bad, issues] =
        test::ReadNode(NodeType::PlacePicture, {{"alignX", "justified"}, {"fit", "left"}});
    CHECK(issues.size() == 2);
    CHECK(Params(bad) == PlacePictureParams{});
}

TEST_CASE("place picture: a setting out of its range is named", "[node:place]")
{
    const auto errors = test::ParamErrors(NodeType::PlacePicture, [](model::Node& node) {
        Params(node).scale = 5.0f;
        Params(node).cropLeft = -0.1f;
        Params(node).alignY = static_cast<model::PlaceAlign>(9);
    });
    CHECK(errors ==
          std::vector<std::string>{"Place picture: scale must be between 0 and 4.",
                                   "Place picture: crop left must be between 0 and 1.",
                                   "Place picture: it's lined up in a way Zebra doesn't know."});
}

TEST_CASE("place picture: a step of its own, its settings redone from wires", "[node:place]")
{
    PlaceScene place;
    Params(place.scene.Node(place.id)).angle = 10.0f;
    const auto still = place.Steps();
    REQUIRE(still.size() == 1);
    CHECK(still[0].place == engine::PlaceStep{place.id, {.angle = 10.0f}});
    CHECK_FALSE(engine::StartsPicture(still));
    CHECK_FALSE(engine::HasModulations(still));

    const std::string lfo = place.scene.Add(NodeType::Lfo);
    const model::Node& node = place.scene.Node(place.id);

    for (const char* param : {"scale", "alignX"})
    {
        const int input = model::ParamInput(node, model::ParamIndex(node, param));
        REQUIRE(model::Connect(place.scene.Graph(), lfo, place.id, input));
    }

    const auto wired = place.Steps();
    CHECK(engine::HasModulations(wired));
    const auto moved = engine::Modulated(wired, {{lfo, 1.0f}});
    CHECK(moved[0].place->settings.scale > 1.0f);
    CHECK(moved[0].place->settings.alignX == model::PlaceAlign::High);
    CHECK(moved[0].place->settings.angle == 10.0f);
}

TEST_CASE("place picture: with nothing wired in, there's no picture", "[node:place]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::PlacePicture);
    model::Connect(scene.Graph(), id, "viewport", 0);
    CHECK_FALSE(engine::CompileProgram(scene.Graph()).ShowsPicture());
}

TEST_CASE("place picture: effects after it keep what's round it see-through", "[node:place]")
{
    PlaceScene place;
    const std::string invert = place.scene.Add(NodeType::Invert);
    model::Connect(place.scene.Graph(), place.id, invert, 0);
    model::Connect(place.scene.Graph(), invert, "viewport", 0);

    const auto steps = place.Steps();
    REQUIRE(steps.size() == 2);
    CHECK(steps[0].place);
    CHECK(steps[1].keepsAlpha);
}

TEST_CASE("place picture: exporting its scene for the web says the player can't draw it",
          "[node:place]")
{
    const PlaceScene place(NodeType::Image);
    const auto plan = model::PlanSceneExportForWeb(place.scene.performance, "scene");
    REQUIRE(plan.has_value());
    CHECK(plan->refusal == "This scene can't be exported for the web yet. "
                           "The web player can't draw: Place picture.");
}

TEST_CASE("place picture: its sliders are under four headings", "[node:place]")
{
    PlaceScene place;
    test::FakeNodeContext context(place.scene);
    const model::Node& node = place.scene.Node(place.id);
    std::vector<std::string> headings;

    for (const app::Control* text :
         test::ControlsOf(NodeType::PlacePicture, app::Control::Kind::Text))
        headings.push_back(text->text(node, context));

    CHECK(headings == std::vector<std::string>{"Place", "Size", "Turn", "Crop"});
    CHECK(test::ParamSliders(NodeType::PlacePicture).size() == 15);
}
