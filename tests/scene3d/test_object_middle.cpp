// Where a Camera's Look at aims (scene3d/ObjectMiddle.hpp), and that SceneOf and the Camera's part
// of the graph carry it.

#include "model/Graph.hpp"
#include "nodes/NodeTestKit.hpp"
#include "scene3d/Aim.hpp"
#include "scene3d/Geometry.hpp"
#include "scene3d/ObjectMiddle.hpp"
#include "scene3d/Scene3d.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

using namespace gv;
using model::NodeType;
using scene3d::WorldPoint;

namespace {

auto MovedBy(test::NodeScene& scene, const std::string& object, float x, float y) -> std::string
{
    const std::string transform = scene.Add(NodeType::Transform, [&](model::Node& node) {
        auto& params = model::ParamsOf<model::TransformParams>(node);
        params.moveX = x;
        params.moveY = y;
    });
    REQUIRE(model::Connect(scene.Graph(), object, transform, 0));
    return transform;
}

auto LookAt(test::NodeScene& scene, const std::string& target) -> std::string
{
    const std::string camera = scene.Add(NodeType::Camera);
    REQUIRE(model::Connect(scene.Graph(), target, camera, model::kCameraLookAtInput));
    return camera;
}

auto TargetOf(test::NodeScene& scene, const std::string& camera) -> std::optional<WorldPoint>
{
    return scene3d::SceneOf(scene.Graph(), scene.Node(camera)).camera.lookAt;
}

/// A Sine LFO's value `cycle` of the way round, as the LFO node makes it.
auto Sine(double cycle) -> float
{
    return static_cast<float>(0.5 + 0.5 * std::sin(2.0 * std::numbers::pi * cycle));
}

} // namespace

TEST_CASE("look at: aims at the average of its objects, after every Transform, and draws none",
          "[scene3d]")
{
    test::NodeScene scene;
    const std::string join = scene.Add(NodeType::JoinObjects);
    REQUIRE(model::Connect(scene.Graph(), MovedBy(scene, scene.Add(NodeType::Box), 4, 0), join, 0));
    REQUIRE(
        model::Connect(scene.Graph(), MovedBy(scene, scene.Add(NodeType::Light), 0, 0), join, 1));
    const std::string camera = LookAt(scene, MovedBy(scene, join, 0, 2));

    const auto target = TargetOf(scene, camera);
    REQUIRE(target);
    // The box at (4, 0, 0) and the light at (0, 3, 0), both then up 2.
    CHECK(*target == WorldPoint{2.0, 3.5, 0.0});

    const auto seen = scene3d::SceneOf(scene.Graph(), scene.Node(camera));
    CHECK(seen.objects.empty());
    CHECK(model::ParamsOf<model::CameraParams>(scene.Node(camera)).slots == 1);
    CHECK(model::ValidateGraph(scene.Graph()).empty());

    // The part of the graph a renderer keeps sees the same.
    const auto part = scene3d::CameraGraph(scene.Graph(), scene.Node(camera));
    CHECK(scene3d::SceneOf(part, *part.Find(camera)).camera.lookAt == target);
}

TEST_CASE("look at: Particles count as where they start; an endless ground has no place",
          "[scene3d]")
{
    test::NodeScene scene;
    const std::string dots = scene.Add(NodeType::Particles, [](model::Node& node) {
        model::ParamsOf<model::ParticlesParams>(node).x = 6.0f;
    });
    CHECK(TargetOf(scene, LookAt(scene, dots)) == WorldPoint{6.0, 0.0, 0.0});

    CHECK_FALSE(TargetOf(scene, LookAt(scene, scene.Add(NodeType::FieldGround))));
    CHECK_FALSE(TargetOf(scene, scene.Add(NodeType::Camera)));
}

TEST_CASE("look at: a Camera's Number wires stay put beside it, and it keeps its wire as objects "
          "are added",
          "[scene3d]")
{
    test::NodeScene scene;
    const std::string camera = LookAt(scene, scene.Add(NodeType::Sphere));
    const std::string lfo = scene.Add(NodeType::Lfo);
    REQUIRE(model::Connect(scene.Graph(), lfo, camera,
                           model::ParamInput(scene.Node(camera), 6))); // travel speed
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Box), camera, 0));

    CHECK(model::ParamsOf<model::CameraParams>(scene.Node(camera)).slots == 2);
    CHECK(scene.Graph().WireInto(camera, model::kCameraLookAtInput) != nullptr);
    CHECK(model::Disconnect(scene.Graph(), camera, model::kCameraLookAtInput));
    CHECK_FALSE(TargetOf(scene, camera));
}

TEST_CASE("look at: a Camera circling on two LFOs keeps a spinning object in the middle",
          "[scene3d]")
{
    test::NodeScene scene;
    const std::string box = scene.Add(NodeType::Box);
    const std::string spin = MovedBy(scene, box, 1, 0);
    const std::string camera = LookAt(scene, spin);
    REQUIRE(model::Connect(scene.Graph(), spin, camera, 0));
    model::Node& node = scene.Node(camera);
    model::ParamsOf<model::CameraParams>(node).z = 0.0f;
    node.depths = {{"positionX", 0.05f}, {"positionZ", 0.05f}}; // 5 each way
    const auto wire = [&](const std::string& to, const char* setting) {
        const std::string lfo = scene.Add(NodeType::Lfo);
        const int param = model::ParamIndex(scene.Node(to), setting);
        REQUIRE(model::Connect(scene.Graph(), lfo, to, model::ParamInput(scene.Node(to), param)));
        return lfo;
    };
    const std::string x = wire(camera, "positionX");
    const std::string z = wire(camera, "positionZ");
    const std::string turning = wire(spin, "rotateY");
    scene3d::AimMemory memory;

    for (int step = 0; step <= 96; ++step)
    {
        const double cycle = step / 96.0;
        const model::SignalValues signals{{x, Sine(cycle + 0.25)},
                                          {z, Sine(cycle)},
                                          {turning, static_cast<float>(std::fmod(cycle * 4, 1))}};
        const auto seen = scene3d::SceneOf(scene.Graph(), scene.Node(camera), signals);
        const auto& view = seen.camera;
        const auto eye = scene3d::EyeOf(view, {});
        CHECK(std::abs(std::hypot(eye[0], eye[2]) - 5.0) < 0.001);
        REQUIRE(view.lookAt);

        const auto& at = seen.objects.at(0).transform;
        const WorldPoint toBox{at[12] - eye[0], at[13] - eye[1], at[14] - eye[2]};
        const auto aim = scene3d::AimAt({view.turn, view.tilt}, toBox, 1.0f, 1.0 / 60, memory);
        memory = aim.memory;
        const auto forward = scene3d::Forward({.turn = aim.facing.turn, .tilt = aim.facing.tilt});
        const double along = forward[0] * toBox[0] + forward[1] * toBox[1] + forward[2] * toBox[2];
        CHECK(along / std::hypot(toBox[0], toBox[1], toBox[2]) > 0.99999);
    }
}
