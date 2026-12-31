// What the previews of 3D object nodes show (thumbnails/ObjectPreview.hpp), without drawing them.

#include "model/Groups.hpp"
#include "nodes/ObjectPatch.hpp"
#include "thumbnails/ObjectPreview.hpp"
#include "thumbnails/PreviewTriggers.hpp"

#include <catch2/catch_approx.hpp>

#include <algorithm>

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
    const auto& place = point->objects.at(0).transform;
    const float away = std::hypot(place[12] - 50.f, place[13] - params.y, place[14] - params.z);
    CHECK(away > 1.f); // outside the sphere, near enough to light it
    CHECK(away < 3.f);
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
