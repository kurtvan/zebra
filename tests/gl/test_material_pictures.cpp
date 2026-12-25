// Pictures on a Camera's objects, drawn on a lane's VideoChain before the Camera (CameraStep::images): any
// picture, another Camera's too, once a frame.

#include "engine/RenderPlan.hpp"
#include "engine/VideoChain.hpp"
#include "gl/TestLane.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace gv;
using model::NodeType;

namespace {

constexpr int kSize = 32;
using Pixel = std::array<std::uint8_t, 4>;

/// A Camera on the viewport that sees one Box filling the middle of its picture, with a picture on it.
struct ScreenScene {
    ScreenScene()
    {
        camera = AddCamera(3.f);
        box = scene.Add(NodeType::Box,
                        [](model::Node& node) { node.params = model::BoxParams{2.f, 2.f, 2.f}; });
        Connect(camera, "viewport", 0);
    }

    auto AddCamera(float z) -> std::string
    {
        return scene.Add(NodeType::Camera, [&](model::Node& node) {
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
            scene.Add(NodeType::Material, [&](model::Node& node) { node.params = params; });
        Connect(object, material, model::kMaterialObjectInput);
        if (!picture.empty())
            Connect(picture, material, model::kMaterialPictureInput);
        return material;
    }

    void Connect(const std::string& from, const std::string& to, int input)
    {
        REQUIRE(model::Connect(scene.Graph(), from, to, input));
    }

    auto Plan() -> engine::LanePlan
    {
        REQUIRE(model::ValidateGraph(scene.Graph()).empty());
        return engine::LanePlanOf(engine::CompileProgram(scene.Graph()), "scene");
    }

    test::NodeScene scene;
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
        const std::string red = scene.Add(NodeType::Box);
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
    lane.chain.StartFrame(0);
    lane.Draw(monitor.Plan().branches.at(0).steps);

    CHECK(lane.At(kSize / 2, kSize / 2) == Pixel{255, 0, 0, 255});
    CHECK(lane.At(kSize / 2, kSize / 2 + 9) == Pixel{0, 0, 0, 255}); // the box, above the red one
}

TEST_CASE("material pictures: a picture is drawn once a frame, however often it's shown", "[gl]")
{
    REQUIRE_GL();
    MonitorScene monitor;
    const auto steps = monitor.Plan().branches.at(0).steps;
    Chain lane;
    lane.chain.StartFrame(0);
    const GLuint first = lane.TrianglesIn(steps);
    const GLuint again = lane.TrianglesIn(steps);
    CHECK(again == 12); // the outer box alone
    CHECK(first >= 24); // the inner one too

    lane.chain.StartFrame(0);
    CHECK(lane.TrianglesIn(steps) == first);
}

TEST_CASE("material pictures: with no video yet, a shape shows its plain colour", "[gl]")
{
    REQUIRE_GL();
    ScreenScene screen;
    const std::string video = screen.scene.Add(NodeType::VideoSource);
    const model::MaterialParams green{.red = 0.f, .green = 1.f, .blue = 0.f};
    screen.Connect(screen.Paint(screen.box, green, video), screen.camera, 0);

    Chain lane;
    lane.chain.StartFrame(0);
    lane.Draw(screen.Plan().branches.at(0).steps);
    CHECK(lane.At(kSize / 2, kSize / 2) == Pixel{0, 255, 0, 255});
}

TEST_CASE("material pictures: on a lane, a preset shows on a box", "[gl]")
{
    REQUIRE_GL();
    ScreenScene screen;
    const std::string preset = screen.scene.Add(NodeType::MilkdropPreset, [](model::Node& node) {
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
