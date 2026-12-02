// Draw field on the GPU (engine/FieldPicture): a field becomes a picture through its window and colour ramp,
// keeps circles round on any canvas, moves with its offset, keeps its last good shader, and feeds presets.

#include "engine/FieldPicture.hpp"
#include "gl/TestLane.hpp"
#include "model/nodes/FieldMathNode.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <memory>
#include <optional>

using namespace gv;
using model::FieldOp;
using model::NodeType;

namespace {

/// A field patch ending in a Draw field on the viewport.
struct Patch
{
    Patch()
    {
        model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
        draw = model::AddNode(graph, NodeType::DrawField, 0.f, 0.f);
        model::Connect(graph, draw, "viewport", 0);
    }
    auto Add(NodeType type, std::vector<std::string> inputs = {}, FieldOp op = FieldOp::Add) -> std::string
    {
        const std::string id = model::AddNode(graph, type, 0.f, 0.f);
        if (type == NodeType::FieldMath)
            graph.Find(id)->params = model::FieldMathDefaults(op);
        for (size_t i = 0; i < inputs.size(); ++i)
            model::Connect(graph, inputs[i], id, static_cast<int>(i));
        return id;
    }
    auto Position(model::Axis axis) -> std::string
    {
        const std::string id = Add(NodeType::Position);
        model::ParamsOf<model::PositionParams>(*graph.Find(id)).axis = axis;
        return id;
    }
    /// Draws `field` (wired into the Draw field now).
    auto Step(const std::string& field) -> engine::FieldStep
    {
        model::Connect(graph, field, draw, 0);
        const auto program = engine::CompileProgram(graph);
        REQUIRE(program.picture);
        REQUIRE(program.picture->steps.front().field);
        return *program.picture->steps.front().field;
    }
    model::Graph graph;
    std::string draw;
};

/// A picture of `width` x `height` that a FieldPicture draws into.
struct Target
{
    Target(int w, int h)
        : width(w), height(h), texture(test::Texture(w, h, {}))
    {
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    ~Target()
    {
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &texture);
    }
    /// The red of the pixel at x, y from the bottom left.
    auto RedAt(int x, int y) const -> int
    {
        std::uint8_t pixel[4] = {};
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return pixel[0];
    }
    /// The red where field point (x, y) is drawn, at scale 1 and no offset: -1..1 spans the height.
    auto RedAtPoint(float x, float y) const -> int
    {
        const float aspect = static_cast<float>(width) / static_cast<float>(height);
        return RedAt(static_cast<int>((x / aspect * 0.5f + 0.5f) * static_cast<float>(width)), static_cast<int>((y * 0.5f + 0.5f) * static_cast<float>(height)));
    }
    int width, height;
    GLuint texture{0}, fbo{0};
};

/// Draws `step` into `target` with a new shader of its own function.
void DrawInto(engine::FieldPicture& picture, const engine::FieldStep& step, Target& target)
{
    picture.Use(std::make_shared<engine::FieldShader>(step.function));
    picture.Draw(step, target.fbo, target.width, target.height);
}

} // namespace

TEST_CASE("draw field: Position x is a gradient from left to right at any resolution, kept by a shader that doesn't link", "[gl][field]")
{
    REQUIRE_GL();
    Patch patch;
    auto step = patch.Step(patch.Position(model::Axis::X));
    const auto broken = std::make_shared<engine::FieldShader>("vec4 gvField(vec3 p)\n{\n    return nonsense;\n}\n");
    CHECK_FALSE(broken->Ok());
    CHECK_FALSE(broken->Error().empty());
    for (int divisor : {1, 2})
    {
        step.divisor = divisor;
        Target target(64, 64);
        engine::FieldPicture picture;
        DrawInto(picture, step, target);
        picture.Use(broken); // keeps drawing with the last good one
        picture.Draw(step, target.fbo, 64, 64);
        CHECK(target.RedAt(1, 32) < 10);
        CHECK(std::abs(target.RedAt(32, 32) - 128) < 6);
        CHECK(target.RedAt(62, 32) > 245);
    }
}

TEST_CASE("draw field: a circle stays round on landscape and portrait canvases", "[gl][field]")
{
    REQUIRE_GL();
    Patch patch;
    const std::string x = patch.Position(model::Axis::X), y = patch.Position(model::Axis::Y);
    const std::string squares = patch.Add(NodeType::FieldMath, {patch.Add(NodeType::FieldMath, {x, x}, FieldOp::Multiply),
                                                                patch.Add(NodeType::FieldMath, {y, y}, FieldOp::Multiply)});
    const std::string circle = patch.Add(NodeType::FieldMath, {squares}, FieldOp::Smoothstep);
    auto& edges = model::ParamsOf<model::FieldMathParams>(*patch.graph.Find(circle));
    edges.low = 0.05f; // radius 0.22 to 0.28
    edges.high = 0.08f;
    auto step = patch.Step(circle);
    step.look.low = 0.f; // inside black, outside white
    for (const auto& [width, height] : {std::pair{192, 108}, std::pair{108, 192}})
    {
        INFO(width << " x " << height);
        Target target(width, height);
        engine::FieldPicture picture;
        DrawInto(picture, step, target);
        for (const auto& [px, py] : {std::pair{0.15f, 0.f}, std::pair{-0.15f, 0.f}, std::pair{0.f, 0.15f}, std::pair{0.f, -0.15f}})
            CHECK(target.RedAtPoint(px, py) < 10);
        for (const auto& [px, py] : {std::pair{0.4f, 0.f}, std::pair{-0.4f, 0.f}, std::pair{0.f, 0.4f}, std::pair{0.f, -0.4f}})
            CHECK(target.RedAtPoint(px, py) > 245);
    }
}

TEST_CASE("draw field: on a lane, an LFO on Offset moves the picture", "[gl][field]")
{
    REQUIRE_GL();
    Patch patch;
    const std::string lfo = patch.Add(NodeType::Lfo);
    model::Connect(patch.graph, lfo, patch.draw, model::ParamInput(*patch.graph.Find(patch.draw), 1)); // offset x
    patch.Step(patch.Position(model::Axis::X));
    test::TestLane lane;
    REQUIRE(lane.Prepare(1, "", engine::LanePlanOf(engine::CompileProgram(patch.graph), "scene")).ok);
    // The centre shows x = offset: 0 (grey) at the LFO's middle, 1 (white) a twentieth of its track above.
    CHECK(std::abs(lane.CentreOf(1, 0.0, {{lfo, 0.5f}})[0] - 128) < 6);
    CHECK(lane.CentreOf(1, 0.0, {{lfo, 0.55f}})[0] > 245);
    CHECK(lane.CentreOf(1, 0.0, {{lfo, 0.45f}})[0] < 10);
}

namespace {

/// Position x drawn black to green (half green at the centre), into `layer` of feedback.milk on the viewport;
/// no layer: the preset alone. The lane plan of that scene.
auto FieldIntoPreset(std::optional<model::PresetLayer> layer) -> engine::LanePlan
{
    Patch patch;
    const std::string preset = patch.Add(NodeType::MilkdropPreset);
    model::ParamsOf<model::MilkdropPresetParams>(*patch.graph.Find(preset)).path = test::kPresets + "feedback.milk";
    model::Disconnect(patch.graph, "viewport", 0);
    model::Connect(patch.graph, preset, "viewport", 0);
    model::Connect(patch.graph, patch.Position(model::Axis::X), patch.draw, 0);
    model::ParamsOf<model::DrawFieldParams>(*patch.graph.Find(patch.draw)).stops = {{0.f, 0.f, 0.f, 0.f}, {1.f, 0.f, 1.f, 0.f}};
    if (layer)
        model::Connect(patch.graph, patch.draw, preset, static_cast<int>(*layer));
    const auto program = engine::CompileProgram(patch.graph);
    REQUIRE(program.Top() != nullptr);
    return engine::LanePlanOf(program, "scene");
}

} // namespace

TEST_CASE("draw field: through a preset's On top, Feedback and Before composite inputs, its picture shows", "[gl][field]")
{
    REQUIRE_GL();
    test::TestLane lane;
    const std::string preset = test::kPresets + "feedback.milk";
    REQUIRE(lane.Prepare(1, preset, FieldIntoPreset(std::nullopt)).ok);
    const auto alone = lane.CentreOf(1);
    CHECK(alone[1] < 10);

    // On top: drawn as it is over the preset's frame.
    REQUIRE(lane.Prepare(2, preset, FieldIntoPreset(model::PresetLayer::OnTop)).ok);
    const auto over = lane.CentreOf(2);
    CHECK(std::abs(over[1] - 128) < 20);
    CHECK(over[0] < 20);
    // Feedback and Before composite: the preset's frame takes it in.
    for (const auto layer : {model::PresetLayer::Feedback, model::PresetLayer::BeforeComposite})
    {
        INFO("layer " << static_cast<int>(layer));
        const auto instance = static_cast<engine::InstanceId>(3 + static_cast<int>(layer));
        REQUIRE(lane.Prepare(instance, preset, FieldIntoPreset(layer)).ok);
        const auto fed = lane.CentreOf(instance);
        CHECK(fed[1] > alone[1] + 40);
        CHECK(fed[0] < 20);
    }
}
