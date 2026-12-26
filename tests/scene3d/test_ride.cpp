// A camera seated on something that moves (scene3d/Ride.hpp), and that SceneOf hands a Camera's
// Ride on what it rides.

#include "model/Graph.hpp"
#include "nodes/NodeTestKit.hpp"
#include "scene3d/Geometry.hpp"
#include "scene3d/Ride.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

using namespace gv;
using Catch::Approx;
using model::NodeType;
using model::TransformParams;
using scene3d::Axes;
using scene3d::Mount;
using scene3d::WorldPoint;

namespace {

auto Near(const WorldPoint& point, const WorldPoint& expected) -> bool
{
    for (size_t i = 0; i < 3; ++i)
        if (std::abs(point[i] - expected[i]) > 1e-5)
            return false;

    return true;
}

auto Near(const Axes& axes, const Axes& expected) -> bool
{
    return Near(axes[0], expected[0]) && Near(axes[1], expected[1]) && Near(axes[2], expected[2]);
}

auto AxesAfter(const TransformParams& params) -> Axes
{
    return scene3d::AxesOf(scene3d::TransformMatrix(params));
}

/// `object` through a Transform that `set` sets up.
auto Through(test::NodeScene& scene,
             const std::string& object,
             const std::function<void(TransformParams&)>& set) -> std::string
{
    const std::string transform = scene.Add(NodeType::Transform, [&](model::Node& node) {
        set(model::ParamsOf<TransformParams>(node));
    });
    REQUIRE(model::Connect(scene.Graph(), object, transform, 0));
    return transform;
}

auto Riding(test::NodeScene& scene, const std::string& object) -> std::string
{
    const std::string camera = scene.Add(NodeType::Camera);
    REQUIRE(model::Connect(scene.Graph(), object, camera, model::kCameraRideOnInput));
    return camera;
}

auto ViewOf(test::NodeScene& scene, const std::string& camera) -> scene3d::CameraView
{
    return scene3d::SceneOf(scene.Graph(), scene.Node(camera)).camera;
}

} // namespace

TEST_CASE("ride: scaling and stretching don't change which way an object is turned", "[scene3d]")
{
    const Axes turned = AxesAfter({.rotateX = 20, .rotateY = 50, .rotateZ = -35});
    TransformParams params{.rotateX = 20, .rotateY = 50, .rotateZ = -35};
    params.scale = 7.0f;
    params.scaleX = 3.0f;
    params.scaleZ = 0.2f;
    CHECK(Near(AxesAfter(params), turned));

    // Stretched after it's turned, which skews it: still unit length and square.
    const auto skew = scene3d::Multiply(scene3d::TransformMatrix({.scaleX = 3.0f}),
                                        scene3d::TransformMatrix({.rotateZ = 30}));
    const Axes axes = scene3d::AxesOf(skew);

    for (size_t a = 0; a < 3; ++a)
        for (size_t b = 0; b < 3; ++b)
        {
            const double dot =
                axes[a][0] * axes[b][0] + axes[a][1] * axes[b][1] + axes[a][2] * axes[b][2];
            CHECK(dot == Approx(a == b ? 1.0 : 0.0).margin(1e-9));
        }
}

TEST_CASE("ride: a mirrored or flattened object gives no turn", "[scene3d]")
{
    CHECK(AxesAfter({.rotateY = 40, .scaleX = -1.0f}) == scene3d::kSceneAxes);
    CHECK(AxesAfter({.rotateY = 40, .scaleY = 0.0f}) == scene3d::kSceneAxes);
    CHECK(AxesAfter({.scale = 0.0f}) == scene3d::kSceneAxes);

    // Flattened after it's turned, so no axis is short.
    const auto squashed = scene3d::Multiply(scene3d::TransformMatrix({.scaleY = 0.0f}),
                                            scene3d::TransformMatrix({.rotateZ = 30}));
    CHECK(scene3d::AxesOf(squashed) == scene3d::kSceneAxes);
}

TEST_CASE("ride: the rider's place and facing are measured along the mount", "[scene3d]")
{
    const WorldPoint middle{1e6, 2.0, -3.0};
    const auto own = scene3d::SeatOn({middle}, {0.0, 1.0, 5.0}, {25.0f, -10.0f});
    CHECK(own.eye == WorldPoint{1e6, 3.0, 2.0}); // carried only, to the bit
    CHECK(own.facing.turn == 25.0f);
    CHECK(own.facing.tilt == -10.0f);
    CHECK(own.facing.roll == 0.0f);

    const auto spun = scene3d::SeatOn({middle, AxesAfter({.rotateY = 90})}, {0.0, 1.0, 5.0}, {});
    CHECK(Near(spun.eye, {1e6 + 5.0, 3.0, -3.0}));
    CHECK(spun.facing.turn == Approx(-90.0f));
    CHECK(spun.facing.roll == Approx(0.0f).margin(1e-4));

    const auto rolled = scene3d::SeatOn({{}, AxesAfter({.rotateZ = 90})}, {0.0, 1.0, 0.0}, {});
    CHECK(Near(rolled.eye, {-1.0, 0.0, 0.0}));
    CHECK(rolled.facing.turn == Approx(0.0f).margin(1e-4));
    CHECK(rolled.facing.roll == Approx(90.0f));

    // Tipped to look straight up: the picture's right stays where the mount's is.
    const auto up = scene3d::SeatOn({{}, AxesAfter({.rotateX = 90})}, {}, {});
    CHECK(up.facing.tilt == Approx(90.0f));
    CHECK(up.facing.turn == Approx(0.0f).margin(1e-4));
    CHECK(up.facing.roll == Approx(0.0f).margin(1e-4));
}

TEST_CASE("ride: a Camera is carried and turned by what's in Ride on, and draws none of it",
          "[scene3d]")
{
    test::NodeScene scene;
    const std::string join = scene.Add(NodeType::JoinObjects);
    const std::string turned = Through(scene, scene.Add(NodeType::Box), [](TransformParams& p) {
        p.moveX = 4;
        p.rotateY = 90;
        p.scale = 3;
    });
    REQUIRE(model::Connect(scene.Graph(), turned, join, 0));
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Box), join, 1));
    const std::string lifted = Through(scene, join, [](TransformParams& p) { p.moveY = 2; });
    const std::string camera = Riding(scene, lifted);

    const auto view = ViewOf(scene, camera);
    REQUIRE(view.ride);
    CHECK(view.ride->middle == WorldPoint{2.0, 2.0, 0.0});
    CHECK(Near(view.ride->axes, AxesAfter({.rotateY = 90}))); // the first object's
    CHECK(scene3d::SceneOf(scene.Graph(), scene.Node(camera)).objects.empty());
    CHECK(model::ValidateGraph(scene.Graph()).empty());

    // The part of the graph a renderer keeps rides the same.
    const auto part = scene3d::CameraGraph(scene.Graph(), scene.Node(camera));
    CHECK(scene3d::SceneOf(part, *part.Find(camera)).camera.ride == view.ride);

    model::ParamsOf<model::CameraParams>(scene.Node(camera)).turnWithIt = false;
    const auto carried = ViewOf(scene, camera);
    CHECK(carried.ride->middle == view.ride->middle);
    CHECK(carried.ride->axes == scene3d::kSceneAxes);
}

TEST_CASE("ride: one object ridden while another is looked at; nothing wired is no ride",
          "[scene3d]")
{
    test::NodeScene scene;
    const std::string moon =
        Through(scene, scene.Add(NodeType::Sphere), [](TransformParams& p) { p.moveX = 4; });
    const std::string camera = Riding(scene, moon);
    const std::string planet = scene.Add(NodeType::Sphere);
    REQUIRE(model::Connect(scene.Graph(), planet, camera, model::kCameraLookAtInput));

    const auto view = ViewOf(scene, camera);
    REQUIRE(view.ride);
    CHECK(view.ride->middle == WorldPoint{4.0, 0.0, 0.0});
    CHECK(view.lookAt == WorldPoint{0.0, 0.0, 0.0});

    CHECK_FALSE(ViewOf(scene, scene.Add(NodeType::Camera)).ride);
    CHECK_FALSE(ViewOf(scene, Riding(scene, scene.Add(NodeType::FieldGround))).ride);
}
