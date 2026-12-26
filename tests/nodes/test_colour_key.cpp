// The Colour key node: model/nodes/ColourKeyNode.cpp, app/nodes/ColourKeyNode.cpp. Its shader:
// tests/gl/test_effect_nodes.cpp.

#include "nodes/NodeTestKit.hpp"

#include "engine/RenderPlan.hpp"

using namespace gv;
using model::ColourKeyParams;
using model::NodeType;

namespace {

auto Key(const model::Node& node) -> const ColourKeyParams&
{
    return model::ParamsOf<ColourKeyParams>(node);
}

auto SetKey(const ColourKeyParams& key)
{
    return [key](model::Node& node) { model::ParamsOf<ColourKeyParams>(node) = key; };
}

/// Every setting changed from its default.
constexpr ColourKeyParams kChanged{.hue = 0.9f,
                                   .hueWidth = 0.3f,
                                   .saturationMin = 0.1f,
                                   .saturationMax = 0.8f,
                                   .brightnessMin = 0.2f,
                                   .brightnessMax = 0.7f,
                                   .softness = 0.4f,
                                   .invert = true};

} // namespace

TEST_CASE("colour key: an effect that keys out a green screen by default", "[node:colour-key]")
{
    const auto& def = model::Def(NodeType::ColourKey);
    CHECK(def.effect);
    CHECK(std::string(def.jsonName) == "colourKey");
    CHECK(std::string(def.displayName) == "Colour key");
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::ColourKey));
    CHECK(node.id == "key-1");
    CHECK(model::InputKind(node, 0) == model::PortKind::Picture);
    CHECK(model::OutputKind(node) == model::PortKind::Picture);

    // Green, a band around it, and greys and near-blacks left alone (their hue is unsteady).
    const auto& key = Key(node);
    CHECK(std::abs(key.hue - 1.f / 3.f) < 1e-6f);
    CHECK(key.hueWidth == 0.2f);
    CHECK(key.saturationMin == 0.25f);
    CHECK(key.saturationMax == 1.f);
    CHECK(key.brightnessMin == 0.15f);
    CHECK(key.brightnessMax == 1.f);
    CHECK(key.softness == 0.05f);
    CHECK_FALSE(key.invert);
}

TEST_CASE("colour key: every setting is 0 to 1, and each one out of range is reported",
          "[node:colour-key]")
{
    CHECK(test::ParamErrors(NodeType::ColourKey, SetKey(kChanged)).empty());
    CHECK(test::ParamErrors(NodeType::ColourKey,
                            SetKey({.hue = 1.f, .hueWidth = 1.f, .softness = 1.f}))
              .empty());

    const ColourKeyParams outside{.hue = 1.5f,
                                  .hueWidth = -0.1f,
                                  .saturationMin = 2.f,
                                  .softness = 1.1f};
    CHECK(test::ParamErrors(NodeType::ColourKey, SetKey(outside)) ==
          std::vector<std::string>{"Colour key: hue must be between 0 and 1.",
                                   "Colour key: hue width must be between 0 and 1.",
                                   "Colour key: saturation min must be between 0 and 1.",
                                   "Colour key: softness must be between 0 and 1."});
}

TEST_CASE(
    "colour key: saved with all eight settings and read back; missing ones keep their defaults",
    "[node:colour-key]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::ColourKey, SetKey(kChanged)));
    CHECK(test::RoundTrip(node) == node);

    auto [partial, issues] = test::ReadNode(NodeType::ColourKey, {{"hue", 0.6}, {"invert", true}});
    ColourKeyParams expected;
    expected.hue = 0.6f;
    expected.invert = true;
    CHECK(Key(partial) == expected);
    CHECK(issues.empty());

    CHECK(test::ReadNode(NodeType::ColourKey, {{"softness", "lots"}}).second.size() == 1);
}

TEST_CASE("colour key: compiles to one pass carrying every setting", "[node:colour-key]")
{
    test::NodeScene scene;
    const std::string preset = scene.Add(NodeType::MilkdropPreset);
    const std::string video = scene.Add(NodeType::VideoSource);
    const std::string key = scene.Add(NodeType::ColourKey, SetKey(kChanged));
    model::Connect(scene.Graph(), preset, "viewport", 0);
    model::Connect(scene.Graph(), video, key, 0);
    model::Connect(scene.Graph(), key, preset, 0);

    const auto plan = engine::LanePlanOf(engine::CompileProgram(scene.Graph()), {});

    REQUIRE(plan.branches.size() == 1);
    const model::EffectPass pass{NodeType::ColourKey,
                                 0.9f,
                                 0.3f,
                                 true,
                                 {0.4f, 0.f, 0.1f, 0.8f, 0.2f, 0.7f}};
    CHECK(plan.branches[0].steps.at(0).effects == std::vector<model::EffectPass>{pass});
}

TEST_CASE("colour key: on the canvas, seven 0..1 sliders and an Invert checkbox, all wireable",
          "[node:colour-key]")
{
    const auto controls = test::ParamSliders(NodeType::ColourKey);
    std::vector<std::string> fields;
    for (const auto& control : controls)
    {
        fields.emplace_back(control.field);
        CHECK(control.min == 0.0);
        CHECK(control.max == 1.0);
    }
    CHECK(fields == std::vector<std::string>{"hue", "hueWidth", "saturationMin", "saturationMax",
                                             "brightnessMin", "brightnessMax", "softness",
                                             "invert"});

    REQUIRE(controls.size() == 8);
    const auto& invert = controls[7];
    CHECK(invert.kind == app::Control::Kind::Checkbox);
    CHECK(std::string(invert.label) == "Invert");
    CHECK(std::string(invert.undo) == "Invert Colour Key");
    CHECK(std::string(invert.undoOff) == "Uninvert Colour Key");
}

TEST_CASE("colour key: clicking Invert turns it on, and again off, one undo step each",
          "[node:colour-key]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::ColourKey);
    test::FakeNodeContext context(scene);
    test::HeadlessUi ui;
    ui.Frame(context, id);
    const ImVec2 invert = test::HeadlessUi::Centre(
        context, "Keeps only the colour you chose, and cuts everything else.");

    ui.Click(context, id, invert);
    CHECK(Key(scene.Node(id)).invert);
    REQUIRE(context.edits.size() == 1);
    CHECK(context.edits[0].label == "Invert Colour Key");

    ui.Click(context, id, invert);
    CHECK_FALSE(Key(scene.Node(id)).invert);
    REQUIRE(context.edits.size() == 2);
    CHECK(context.edits[1].label == "Uninvert Colour Key");
}
