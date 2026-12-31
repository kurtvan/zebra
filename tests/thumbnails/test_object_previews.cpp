// What the previews of 3D object nodes show (thumbnails/ObjectPreview.hpp), without drawing them.

#include "model/Groups.hpp"
#include "nodes/ObjectPatch.hpp"
#include "thumbnails/ObjectPreview.hpp"
#include "thumbnails/PreviewTriggers.hpp"

#include <catch2/catch_approx.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

using namespace gv;
using Catch::Approx;
using model::NodeType;
using test::ObjectPatch;

namespace {

auto SceneOf(const model::Graph& graph,
             const std::string& node,
             const model::SignalValues& signals = {}) -> std::optional<scene3d::Scene>
{
    return thumbnails::SceneForObjectPreview(
        thumbnails::PartForObjectPreview(model::Flatten(graph), node), signals, nullptr);
}

/// How far light `light` of `scene` is from the middle of its first object.
auto AwayFromSphere(const scene3d::Scene& scene, size_t light) -> float
{
    const auto& at = scene.lights.at(light).position;
    const auto& place = scene.objects.at(0).transform;
    return std::hypot(at[0] - place[12], at[1] - place[13], at[2] - place[14]);
}

} // namespace

TEST_CASE("object previews: every node with a 3D object has one, and a Camera its picture",
          "[previews]")
{
    for (const model::NodeDef& def : model::NodeDefs())
    {
        test::NodeScene scene;
        if (def.type == NodeType::Viewport)
            continue;

        const model::Node& node = scene.Node(scene.Add(def.type));
        const bool makesObjects = model::OutputKind(node) == model::PortKind::Scene3D;
        CAPTURE(def.jsonName);
        CHECK(thumbnails::HasObjectPreview(node) ==
              (makesObjects && def.type != NodeType::Particles));
    }
}

TEST_CASE("object previews: each node shows its own step", "[previews]")
{
    ObjectPatch patch;
    model::ParamsOf<model::TransformParams>(patch.scene.Node(patch.transform)).rotateZ = 90.f;
    const model::Graph& graph = patch.scene.Graph();

    const auto box = SceneOf(graph, patch.box);
    REQUIRE(box->objects.size() == 1);
    CHECK(box->objects[0].material.colour[1] == Approx(0.8f)); // no Material yet
    CHECK(box->lights.size() == 1);

    // The Material on a sphere, whatever's wired in.
    const auto material = SceneOf(graph, patch.material);
    REQUIRE(material->objects.size() == 1);
    CHECK(material->objects[0].kind == NodeType::Sphere);
    CHECK(material->objects[0].material.colour[1] == 0.f);

    const auto transform = SceneOf(graph, patch.transform);
    REQUIRE(transform->objects.size() == 1);
    CHECK(transform->objects[0].kind == NodeType::Box);
    CHECK(transform->objects[0].material.colour[1] == 0.f);
    CHECK(transform->objects[0].transform[1] == Approx(1.f)); // its x points up
}

TEST_CASE("object previews: a light shows what it lights", "[previews]")
{
    test::NodeScene scene;
    const std::string light = scene.Add(NodeType::Light);
    const auto sun = SceneOf(scene.Graph(), light);
    REQUIRE(sun->objects.size() == 1);
    CHECK(sun->objects[0].kind == NodeType::Sphere);
    CHECK(sun->lights.at(0).nodeId == light);

    auto& params = model::ParamsOf<model::LightParams>(scene.Node(light));
    params.kind = model::LightKind::Point;
    params.x = 50.f;
    const auto point = SceneOf(scene.Graph(), light);
    CHECK(AwayFromSphere(*point, 0) > 1.f); // outside the sphere, near enough to light it
    CHECK(AwayFromSphere(*point, 0) < 3.f);

    // Another 100 to its left: both light it still, from either side.
    const std::string other = scene.Add(NodeType::Light);
    scene.Node(other).params = model::LightParams{.kind = model::LightKind::Point, .x = -50.f};
    const std::string join = scene.Add(NodeType::JoinObjects);
    for (const auto& [input, from] : {std::pair(0, light), std::pair(1, other)})
    {
        model::Connect(scene.Graph(), from, join, input);
        model::FollowWires(scene.Graph());
    }
    const auto both = SceneOf(scene.Graph(), join);
    REQUIRE(both->lights.size() == 2);
    CHECK(both->lights[0].position[0] == Approx(1.f));
    CHECK(both->lights[1].position[0] == Approx(-1.f));
    CHECK(AwayFromSphere(*both, 0) < 3.f);
    CHECK(AwayFromSphere(*both, 1) < 3.f);
}

TEST_CASE("object previews: with nothing to see, or far too much, there's no scene", "[previews]")
{
    test::NodeScene scene;
    std::string join = scene.Add(NodeType::JoinObjects);
    CHECK_FALSE(SceneOf(scene.Graph(), join));
    CHECK_FALSE(SceneOf(scene.Graph(), scene.Add(NodeType::FieldShape))); // no field wired in
    CHECK_FALSE(SceneOf(scene.Graph(), "gone"));

    model::Connect(scene.Graph(), scene.Add(NodeType::Box), join, 0);
    model::FollowWires(scene.Graph());
    CHECK(SceneOf(scene.Graph(), join)->objects.size() == 1);

    // Doubled 40 times: more boxes than there's time to walk.
    for (int i = 0; i < 40; ++i)
    {
        const std::string next = scene.Add(NodeType::JoinObjects);
        model::Connect(scene.Graph(), join, next, 0);
        model::FollowWires(scene.Graph());
        model::Connect(scene.Graph(), join, next, 1);
        model::FollowWires(scene.Graph());
        join = next;
    }
    CHECK_FALSE(SceneOf(scene.Graph(), join));
}

TEST_CASE("object previews: particles show once the live show has dots of theirs", "[previews]")
{
    test::NodeScene scene;
    const std::string particles = scene.Add(NodeType::Particles);
    const std::string box = scene.Add(NodeType::Box);
    const std::string transform = scene.Add(NodeType::Transform);
    const std::string join = scene.Add(NodeType::JoinObjects);
    model::Graph& graph = scene.Graph();
    model::ParamsOf<model::TransformParams>(scene.Node(transform)).moveX = 5.f;
    model::Connect(graph, particles, transform, 0);
    model::Connect(graph, transform, join, 0);
    model::FollowWires(graph);
    model::Connect(graph, box, join, 1);
    model::FollowWires(graph);

    const auto sceneOf = [&](const std::string& node, const scene3d::DotsByNode& dots) {
        return thumbnails::SceneForObjectPreview(thumbnails::PartForObjectPreview(graph, node), {},
                                                 nullptr, dots);
    };
    CHECK_FALSE(sceneOf(particles, {}));
    CHECK_FALSE(sceneOf(transform, {}));
    CHECK(sceneOf(join, {})->objects.size() == 1); // the Box alone

    const auto copy = std::make_shared<const scene3d::CopiedDots>();
    CHECK(sceneOf(particles, {{particles, copy}})->objects.size() == 1);
    CHECK_FALSE(sceneOf(particles, {{"another", copy}}));
    const auto both = sceneOf(join, {{particles, copy}});
    REQUIRE(both->objects.size() == 2);

    // Framed where the Transform puts them, with room for the size of a dot.
    const auto moved = sceneOf(transform, {{particles, copy}});
    const auto ball = thumbnails::BallAroundAll(
        *moved, {{particles, {{-1.f, 0.f, 0.f}, {0.f, 0.f, 0.f}, {1.f, 0.f, 0.f}}}});
    REQUIRE(ball);
    CHECK(ball->middle[0] == Approx(5.f));
    CHECK(ball->radius == Approx(1.f + 0.03f));
    CHECK_FALSE(thumbnails::BallAroundAll(*moved, {}));
    CHECK(thumbnails::BallAroundAll(*both, {})->middle[0] == Approx(0.f)); // the Box's
}
