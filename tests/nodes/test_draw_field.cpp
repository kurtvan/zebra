// The Draw field node: model/nodes/DrawFieldNode.cpp, app/nodes/DrawFieldNode.cpp, and how the render plan
// draws it (engine/RenderPlan's FieldStep). Its pictures on the GPU: tests/gl/test_draw_field_picture.cpp.

#include "nodes/NodeTestKit.hpp"

#include "engine/RenderPlan.hpp"
#include "model/PerformanceJson.hpp"
#include "model/nodes/FieldMathNode.hpp"

using namespace gv;
using model::DrawFieldParams;
using model::NodeType;

namespace {

/// Position x -> Smoothstep -> Draw field -> Viewport.
struct FieldScene
{
    FieldScene()
    {
        position = scene.Add(NodeType::Position);
        smooth = scene.Add(NodeType::FieldMath, [](model::Node& n) { n.params = model::FieldMathDefaults(model::FieldOp::Smoothstep); });
        draw = scene.Add(NodeType::DrawField);
        REQUIRE(model::Connect(scene.Graph(), position, smooth, 0));
        REQUIRE(model::Connect(scene.Graph(), smooth, draw, 0));
        REQUIRE(model::Connect(scene.Graph(), draw, "viewport", 0));
    }
    auto Field() -> engine::FieldStep
    {
        const auto program = engine::CompileProgram(scene.Graph());
        REQUIRE(program.ShowsPicture());
        REQUIRE(program.picture->steps.size() == 1);
        REQUIRE(program.picture->steps[0].field);
        return *program.picture->steps[0].field;
    }
    test::NodeScene scene;
    std::string position, smooth, draw;
};

} // namespace

TEST_CASE("draw field: a Field input, a Picture output, black to white over -1..1, in the Fields folder", "[node:draw_field]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::DrawField));
    CHECK(node.id == "draw-field-1");
    CHECK(model::OutputKind(node) == model::PortKind::Picture);
    CHECK(model::InputCount(node) == 1 + 6); // the field, then its sliders' modulation inputs
    CHECK(model::InputKind(node, 0) == model::PortKind::Field);
    const auto& params = model::ParamsOf<DrawFieldParams>(node);
    CHECK((params.low == -1.f && params.high == 1.f));
    CHECK(params.stops == std::vector<model::ColourStop>{{0.f, 0.f, 0.f, 0.f}, {1.f, 1.f, 1.f, 1.f}});
    CHECK(app::Ui(NodeType::DrawField).folder == app::AddFolder::Fields);
    test::FakeNodeContext context(scene);
    CHECK(app::NodeInputs(node, context).at(0).kind == model::PortKind::Field);
}

TEST_CASE("draw field: its window, ramp and resolution are saved and read back; a bad ramp is reported", "[node:draw_field]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::DrawField, [](model::Node& n) {
        auto& params = model::ParamsOf<DrawFieldParams>(n);
        params.scale = 2.f;
        params.offsetY = -3.f;
        params.stops.push_back({0.5f, 1.f, 0.f, 0.25f});
        params.resolution = model::IsfResolution::Quarter;
    }));
    CHECK(test::RoundTrip(node) == node);
    const auto [read, issues] = test::ReadNode(NodeType::DrawField, {{"stops", {{0, 1, 0}}}});
    CHECK(model::ParamsOf<DrawFieldParams>(read).stops == DrawFieldParams{}.stops);
    CHECK(issues.size() == 1);
    CHECK(test::ParamErrors(NodeType::DrawField, [](model::Node& n) { model::ParamsOf<DrawFieldParams>(n).stops.pop_back(); }) ==
          std::vector<std::string>{"Draw field: its colour ramp has 2 to 8 colours."});
    CHECK(test::ParamErrors(NodeType::DrawField, [](model::Node& n) { model::ParamsOf<DrawFieldParams>(n).stops[1].green = 2.f; }) ==
          std::vector<std::string>{"Draw field: its colour ramp's places and colours are between 0 and 1."});
}

TEST_CASE("draw field: its picture goes anywhere a picture goes", "[node:draw_field]")
{
    FieldScene field;
    CHECK(model::ValidateGraph(field.scene.Graph()).empty());
    // Into a preset beside a video: the field is a picture of its own, not a second video.
    const std::string preset = field.scene.Add(NodeType::MilkdropPreset);
    REQUIRE(model::Connect(field.scene.Graph(), field.draw, preset, static_cast<int>(model::PresetLayer::OnTop)));
    REQUIRE(model::Connect(field.scene.Graph(), field.scene.Add(NodeType::VideoSource), preset, static_cast<int>(model::PresetLayer::Feedback)));
    CHECK(model::ValidateGraph(field.scene.Graph()).empty());
}

TEST_CASE("draw field: compiles to a picture that starts its own branch; nothing wired draws nothing", "[node:draw_field]")
{
    FieldScene field;
    const auto step = field.Field();
    CHECK(engine::StartsPicture({engine::VideoStep{.field = step}}));
    CHECK(step.function.find("vec4 gvField(vec3 p)") != std::string::npos);
    CHECK(step.uniforms == std::vector<float>{0.f, 1.f}); // the Smoothstep's edges
    CHECK_FALSE(step.modulated);

    // A slider moved: new numbers, the same shader text, so the lane doesn't recompile.
    model::ParamsOf<model::FieldMathParams>(field.scene.Node(field.smooth)).high = 0.5f;
    CHECK(field.Field().function == step.function);
    CHECK(field.Field().uniforms == std::vector<float>{0.f, 0.5f});

    model::Disconnect(field.scene.Graph(), field.draw, 0);
    const auto unwired = engine::CompileProgram(field.scene.Graph());
    REQUIRE(unwired.picture);
    CHECK(unwired.picture->steps.empty()); // black
}

TEST_CASE("draw field: Number wires move its window and its field's settings each frame", "[node:draw_field]")
{
    FieldScene field;
    const std::string lfo = field.scene.Add(NodeType::Lfo);
    auto& graph = field.scene.Graph();
    REQUIRE(model::Connect(graph, lfo, field.draw, model::ParamInput(field.scene.Node(field.draw), 1))); // offset x
    REQUIRE(model::Connect(graph, lfo, field.smooth, model::ParamInput(field.scene.Node(field.smooth), model::ParamIndex(field.scene.Node(field.smooth), "high"))));
    const auto step = field.Field();
    REQUIRE(step.modulated);
    CHECK(engine::HasModulations({engine::VideoStep{.field = step}}));

    const auto moved = engine::Modulated({engine::VideoStep{.field = step}}, {{lfo, 1.f}}).front().field;
    CHECK(moved->look.offsetX == 10.f); // the top of its track, at depth 1
    CHECK(moved->uniforms[1] == 10.f);
    CHECK(engine::Modulated({engine::VideoStep{.field = step}}, {{lfo, 0.5f}}).front().field->look.offsetX == 0.f);
}
