// The Invert node: model/nodes/InvertNode.cpp, app/nodes/InvertNode.cpp. Its shader: tests/gl/test_effect_nodes.cpp.

#include "nodes/NodeTestKit.hpp"

#include "engine/RenderPlan.hpp"

using namespace gv;
using model::NodeType;

namespace {

auto Amount(const model::Node& node) -> float
{
    return model::ParamsOf<model::InvertParams>(node).amount;
}

auto SetAmount(float value)
{
    return
        [value](model::Node& node) { model::ParamsOf<model::InvertParams>(node).amount = value; };
}

} // namespace

TEST_CASE("invert: an effect, video in and out, fully inverting by default", "[node:invert]")
{
    const auto& def = model::Def(NodeType::Invert);
    CHECK(def.effect);
    CHECK(std::string(def.jsonName) == "invert");
    CHECK(std::string(def.displayName) == "Invert");
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::Invert));
    CHECK(node.id == "invert-1");
    CHECK(Amount(node) == 1.0f);
    CHECK(model::OutputKind(node) == model::PortKind::Picture);
    CHECK(model::InputCount(node) == 2); // the video, and Amount's modulation input
}

TEST_CASE("invert: amount is 0 to 1", "[node:invert]")
{
    CHECK(test::ParamErrors(NodeType::Invert, SetAmount(0.f)).empty());
    CHECK(test::ParamErrors(NodeType::Invert, SetAmount(1.f)).empty());
    CHECK(test::ParamErrors(NodeType::Invert, SetAmount(1.5f)) ==
          std::vector<std::string>{"Invert: amount must be between 0 and 1."});
    CHECK(test::ParamErrors(NodeType::Invert, SetAmount(-0.1f)).size() == 1);
}

TEST_CASE("invert: saved as \"amount\" and read back; missing, it fully inverts", "[node:invert]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Invert, SetAmount(0.25f)));
    CHECK(test::RoundTrip(node) == node);

    auto [read, issues] = test::ReadNode(NodeType::Invert, {{"amount", 0.5}});
    CHECK(Amount(read) == 0.5f);
    CHECK(issues.empty());

    CHECK(Amount(test::ReadNode(NodeType::Invert, nlohmann::json::object()).first) == 1.0f);
    CHECK(test::ReadNode(NodeType::Invert, {{"amount", "all"}}).second.size() == 1);
}

TEST_CASE("invert: compiles to an invert pass carrying its amount", "[node:invert]")
{
    test::NodeScene scene;
    const std::string preset = scene.Add(NodeType::MilkdropPreset);
    const std::string video = scene.Add(NodeType::VideoSource);
    const std::string invert = scene.Add(NodeType::Invert, SetAmount(0.6f));
    model::Connect(scene.Graph(), preset, "viewport", 0);
    model::Connect(scene.Graph(), video, invert, 0);
    model::Connect(scene.Graph(), invert, preset, 0);

    const auto plan = engine::LanePlanOf(engine::CompileProgram(scene.Graph()), {});

    REQUIRE(plan.branches.size() == 1);
    CHECK(plan.branches[0].steps.at(0).effects ==
          std::vector<model::EffectPass>{{NodeType::Invert, 0.6f, 0.f, false}});
}

TEST_CASE("invert: on the canvas, a video input and a 0..1 Amount slider", "[node:invert]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Invert);
    test::FakeNodeContext context(scene);
    CHECK(app::NodeTitle(scene.Node(id), context) == "Invert");
    CHECK(app::NodeInputs(scene.Node(id), context) ==
          std::vector<app::InputSpec>{{0, {}, model::PortKind::Picture, "Video"}});

    const auto sliders = test::ParamSliders(NodeType::Invert);
    REQUIRE(sliders.size() == 1);
    CHECK(sliders[0].min == 0.0);
    CHECK(sliders[0].max == 1.0);
    CHECK(std::string(sliders[0].undo) == "Change Invert Amount");
    CHECK(std::string(sliders[0].field) == "amount");
}

TEST_CASE("invert: dragging the slider to its left end turns the inversion off", "[node:invert]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Invert);
    test::FakeNodeContext context(scene);
    test::HeadlessUi ui;
    ui.Frame(context, id);

    const auto rect = context.itemRects.at("(slider)");
    const float middle = (rect.first.y + rect.second.y) * 0.5f;
    ui.Drag(context, id, ImVec2(rect.first.x + 40.f, middle), ImVec2(rect.first.x + 3.f, middle));

    CHECK(Amount(scene.Node(id)) < 0.1f);
    REQUIRE_FALSE(context.edits.empty());
    CHECK(context.LastEdit() == "Change Invert Amount");
    CHECK(context.endedEdits == 1);
}
