// Pictures on a Camera's objects, drawn on a lane's VideoChain before the Camera
// (CameraStep::images): any picture, another Camera's too, once a frame.

#include "engine/RenderPlan.hpp"
#include "engine/VideoChain.hpp"
#include "gl/TestLane.hpp"
#include "model/Graph.hpp"
#include "model/nodes/NodeDef.hpp"

#include <catch2/catch_test_macros.hpp>

#include <functional>

using namespace gv;
using model::NodeType;

namespace {

constexpr int kSize = 32;
using Pixel = std::array<std::uint8_t, 4>;

/// A Camera on the viewport that sees one Box filling the middle of its picture, with a picture on
/// it.
struct ScreenScene {
    ScreenScene()
    {
        Add(NodeType::Viewport);
        camera = AddCamera(3.f);
        box = Add(NodeType::Box,
                  [](model::Node& node) { node.params = model::BoxParams{2.f, 2.f, 2.f}; });
        Connect(camera, "viewport", 0);
    }

    auto Add(NodeType type, const std::function<void(model::Node&)>& configure = {}) -> std::string
    {
        const std::string id = model::AddNode(graph, type, 0.f, 0.f);
        if (configure)
            configure(*graph.Find(id));
        return id;
    }

    auto AddCamera(float z) -> std::string
    {
        return Add(NodeType::Camera, [&](model::Node& node) {
            auto& params = model::ParamsOf<model::CameraParams>(node);
            params.y = 0.f;
            params.z = z;
            params.resolution = model::IsfResolution::Full;
        });
    }

    /// `object` painted with `params`, unlit, and the picture of `picture` if it has one.
    auto Paint(const std::string& object, model::MaterialParams params, const std::string& picture)
        -> std::string
    {
        params.unlit = true;
        const std::string material =
            Add(NodeType::Material, [&](model::Node& node) { node.params = params; });
        Connect(object, material, model::kMaterialObjectInput);
        if (!picture.empty())
            Connect(picture, material, model::kMaterialPictureInput);
        return material;
    }

    void Connect(const std::string& from, const std::string& to, int input)
    {
        REQUIRE(model::Connect(graph, from, to, input));
    }

    auto Plan() -> engine::LanePlan
    {
        REQUIRE(model::ValidateGraph(graph).empty());
        return engine::LanePlanOf(engine::CompileProgram(graph), "scene");
    }

    model::Graph graph;
    std::string camera;
    std::string box;
};

/// Draws plans' pictures and reads them back.
struct Chain {
    /// Draws `steps`, as the next part of the frame StartFrame began.
    void Draw(const std::vector<engine::VideoStep>& steps)
    {
        chain.RunSteps(0, steps, {}, buffers, {}, picture, scratch, kSize, kSize);
    }

    /// The triangles drawn by `Draw(steps)`.
    auto TrianglesIn(const std::vector<engine::VideoStep>& steps) -> GLuint
    {
        GLuint query = 0;
        GLuint triangles = 0;
        glGenQueries(1, &query);
        glBeginQuery(GL_PRIMITIVES_GENERATED, query);
        Draw(steps);
        glEndQuery(GL_PRIMITIVES_GENERATED);
        glGetQueryObjectuiv(query, GL_QUERY_RESULT, &triangles);
        glDeleteQueries(1, &query);
        return triangles;
    }

    [[nodiscard]] auto At(int x, int y) const -> Pixel
    {
        Pixel pixel{};
        glBindFramebuffer(GL_FRAMEBUFFER, picture.fbo);
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return pixel;
    }

    engine::VideoChain chain;
    engine::IsfNodeBuffers buffers;
    engine::TargetStack targets;
    engine::RenderTarget picture = targets.Take(kSize, kSize);
    engine::RenderTarget scratch = targets.Take(kSize, kSize);
};

/// A ScreenScene whose box shows what a second Camera sees: a red box in its middle, on black.
struct MonitorScene : ScreenScene {
    MonitorScene()
    {
        inner = AddCamera(5.f);
        const std::string red = Add(NodeType::Box);
        Connect(Paint(red, {.red = 1.f, .green = 0.f, .blue = 0.f}, ""), inner, 0);
        Connect(Paint(box, {}, inner), camera, 0);
    }

    std::string inner;
};

} // namespace

TEST_CASE("material pictures: one Camera's picture shows on a box another Camera sees", "[gl]")
{
    REQUIRE_GL();
    MonitorScene monitor;
    Chain lane;
    lane.chain.StartFrame({});
    lane.Draw(monitor.Plan().branches.at(0).steps);

    CHECK(lane.At(kSize / 2, kSize / 2) == Pixel{255, 0, 0, 255});
    CHECK(lane.At(kSize / 2, kSize / 2 + 9) == Pixel{0, 0, 0, 255}); // the box, above the red one
}

TEST_CASE("material pictures: a picture is drawn once a frame, however often it's shown", "[gl]")
{
    REQUIRE_GL();
    MonitorScene monitor;
    auto steps = monitor.Plan().branches.at(0).steps;
    Chain lane;
    lane.chain.StartFrame({});
    const GLuint first = lane.TrianglesIn(steps);
    const GLuint again = lane.TrianglesIn(steps);
    CHECK(again == 12); // the outer box alone
    CHECK(first >= 24); // the inner one too

    steps[0].camera->images[0].materialPicture = 1; // as another path would have
    CHECK(lane.TrianglesIn(steps) == first);

    lane.chain.StartFrame({});
    CHECK(lane.TrianglesIn(steps) == first);
}

TEST_CASE("material pictures: with no video yet, a shape shows its plain colour", "[gl]")
{
    REQUIRE_GL();
    ScreenScene screen;
    const std::string video = screen.Add(NodeType::VideoSource);
    const model::MaterialParams green{.red = 0.f, .green = 1.f, .blue = 0.f};
    screen.Connect(screen.Paint(screen.box, green, video), screen.camera, 0);

    Chain lane;
    lane.chain.StartFrame({});
    lane.Draw(screen.Plan().branches.at(0).steps);
    CHECK(lane.At(kSize / 2, kSize / 2) == Pixel{0, 255, 0, 255});
}

TEST_CASE("material pictures: on a lane, a preset shows on a box", "[gl]")
{
    REQUIRE_GL();
    ScreenScene screen;
    const std::string preset = screen.Add(NodeType::MilkdropPreset, [](model::Node& node) {
        model::ParamsOf<model::MilkdropPresetParams>(node).path = test::kPresets + "red.milk";
    });
    screen.Connect(screen.Paint(screen.box, {}, preset), screen.camera, 0);

    test::TestLane lane;
    REQUIRE(lane.Prepare(1, "", screen.Plan()).ok);
    const auto centre = lane.CentreOf(1);
    CHECK(centre[0] > 200);
    CHECK(centre[1] < 40);
    CHECK(centre[2] < 40);
}
