// The Text node: model/nodes/TextNode.cpp, app/nodes/TextNode.cpp.

#include "nodes/NodeTestKit.hpp"

#include "engine/RenderPlan.hpp"
#include "model/PerformanceJson.hpp"
#include "model/WebExport.hpp"

using namespace gv;
using model::NodeType;
using model::TextParams;

namespace {

auto Params(model::Node& node) -> TextParams&
{
    return model::ParamsOf<TextParams>(node);
}

/// A scene with a Text wired to the viewport.
struct TextScene {
    TextScene()
    {
        id = scene.Add(NodeType::Text);
        model::Connect(scene.Graph(), id, "viewport", 0);
    }

    auto Steps() -> std::vector<engine::VideoStep>
    {
        return engine::CompileProgram(scene.Graph()).picture->steps;
    }

    test::NodeScene scene;
    std::string id;
};

} // namespace

TEST_CASE("text: a picture of its own, in Fira Mono, white in the middle", "[node:text]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Text));
    CHECK(node.id == "text-1");
    CHECK(model::OutputKind(node) == model::PortKind::Picture);
    CHECK(model::ParamInput(node, 0) == 0); // only its settings' inputs
    CHECK(model::MakesOwnPicture(node));
    CHECK(Params(node).text == "Text");
    CHECK(Params(node).font.empty());
}

TEST_CASE("text: feeds presets, effects, switchers and the viewport", "[node:text]")
{
    test::NodeScene scene;
    const std::string text = scene.Add(NodeType::Text);
    const std::string preset = scene.Add(NodeType::MilkdropPreset);
    const int onTop = static_cast<int>(model::PresetLayer::OnTop);

    CHECK(model::ConnectErrors(scene.Graph(), text, preset, onTop).empty());
    CHECK(model::ConnectErrors(scene.Graph(), text, scene.Add(NodeType::Contrast), 0).empty());
    CHECK(model::ConnectErrors(scene.Graph(), text, scene.Add(NodeType::Switcher), 0).empty());
    CHECK(model::ConnectErrors(scene.Graph(), text, "viewport", 0).empty());
}

TEST_CASE("text: saved with its lines, font and alignment, and read back", "[node:text]")
{
    TextScene text;
    auto& node = text.scene.Node(text.id);
    Params(node).text = "Two\nlines, caf\u00e9";
    Params(node).font = "/p/Name.otf";

    for (const auto align :
         {model::TextAlign::Left, model::TextAlign::Centre, model::TextAlign::Right})
    {
        Params(node).align = align;
        CHECK(test::RoundTrip(node) == node);
    }

    const auto loaded =
        model::ParsePerformance(model::SerializePerformance(text.scene.performance));
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes.at(0).graph == text.scene.Graph());

    auto [bad, issues] = test::ReadNode(NodeType::Text, {{"align", "justified"}});
    CHECK(issues.size() == 1);
    CHECK(Params(bad).align == model::TextAlign::Left);
}

TEST_CASE("text: on the viewport it starts the picture, and wires redo its look", "[node:text]")
{
    TextScene text;
    const auto still = text.Steps();
    REQUIRE(still.size() == 1);
    CHECK(still[0].text == engine::TextStep{text.id, TextParams{}});
    CHECK(engine::StartsPicture(still));
    CHECK_FALSE(engine::HasModulations(still));

    const std::string lfo = text.scene.Add(NodeType::Lfo);
    const model::Node& node = text.scene.Node(text.id);
    const int size = model::ParamInput(node, model::ParamIndex(node, "size"));
    REQUIRE(model::Connect(text.scene.Graph(), lfo, text.id, size));

    const auto wired = text.Steps();
    CHECK(engine::HasModulations(wired));
    const auto moved = engine::Modulated(wired, {{lfo, 1.0f}});
    CHECK(moved[0].text->look.size > TextParams{}.size);
    CHECK(moved[0].text->look.text == "Text");
}

TEST_CASE("text: effects after it keep its transparency; after an image they don't", "[node:text]")
{
    TextScene text;
    const std::string contrast = text.scene.Add(NodeType::Contrast);
    const std::string invert = text.scene.Add(NodeType::Invert);
    model::Connect(text.scene.Graph(), text.id, contrast, 0);
    model::Connect(text.scene.Graph(), contrast, invert, 0);
    model::Connect(text.scene.Graph(), invert, "viewport", 0);

    const auto steps = text.Steps();
    REQUIRE(steps.size() == 2);
    CHECK(steps[1].effects.size() == 2);
    CHECK(steps[1].keepsAlpha);

    model::Connect(text.scene.Graph(), text.scene.Add(NodeType::Image), contrast, 0);
    CHECK_FALSE(text.Steps().at(1).keepsAlpha);
}

TEST_CASE("text: an effect after a switcher keeps its transparency while it fades", "[node:text]")
{
    TextScene text;
    model::Graph& graph = text.scene.Graph();
    const std::string switcher = text.scene.Add(NodeType::Switcher);
    const std::string invert = text.scene.Add(NodeType::Invert);
    model::Connect(graph, text.id, switcher, 0);
    model::Connect(graph, text.scene.Add(NodeType::VideoSource), switcher, 1);
    model::Connect(graph, text.scene.Add(NodeType::VideoSource), switcher, 2);
    model::Connect(graph, switcher, invert, 0);
    model::Connect(graph, invert, "viewport", 0);

    const auto invertKeepsAlpha = [&](int passing, int fadingOut) {
        const engine::SwitcherSelection fade{{switcher, {passing, fadingOut}}};
        const auto steps = engine::CompileProgram(graph, fade).picture->steps;
        REQUIRE(steps.back().effects.size() == 1);
        return steps.back().keepsAlpha;
    };

    CHECK(invertKeepsAlpha(0, -1));
    CHECK(invertKeepsAlpha(0, 1)); // the Text comes in
    CHECK(invertKeepsAlpha(1, 0)); // and goes out
    CHECK_FALSE(invertKeepsAlpha(1, 2));
}

TEST_CASE("text: exporting its scene for the web says the player can't draw it", "[node:text]")
{
    const TextScene text;
    const auto plan = model::PlanSceneExportForWeb(text.scene.performance, "scene");
    REQUIRE(plan.has_value());
    CHECK(plan->refusal == "This scene can't be exported for the web yet. "
                           "The web player can't draw: Text.");
}
