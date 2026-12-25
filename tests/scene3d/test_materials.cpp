// Which Material each 3D object has when it reaches a Camera (scene3d/Scene3d.hpp).

#include "nodes/NodeTestKit.hpp"

#include "scene3d/Scene3d.hpp"

using namespace gv;
using model::MaterialParams;
using model::NodeType;
using scene3d::Vec3;

namespace {

constexpr MaterialParams kRed{.red = 1.f, .green = 0.f, .blue = 0.f};
constexpr MaterialParams kBlue{.red = 0.f, .green = 0.f, .blue = 1.f};

/// `object` through a node of `type`, set up by `configure`; returns that node's id.
auto Through(test::NodeScene& scene,
             NodeType type,
             const std::string& object,
             const std::function<void(model::Node&)>& configure = {}) -> std::string
{
    const std::string id = scene.Add(type, configure);
    REQUIRE(model::Connect(scene.Graph(), object, id, 0));
    return id;
}

auto Paint(test::NodeScene& scene, const std::string& object, const MaterialParams& params)
    -> std::string
{
    return Through(scene, NodeType::Material, object,
                   [&](model::Node& node) { model::ParamsOf<MaterialParams>(node) = params; });
}

/// What a new Camera with `object` wired into it sees.
auto SeenThrough(test::NodeScene& scene,
                 const std::string& object,
                 const model::SignalValues& signals = {}) -> scene3d::Scene
{
    const std::string camera = Through(scene, NodeType::Camera, object);
    REQUIRE(model::ValidateGraph(scene.Graph()).empty());

    // What the engine keeps of the graph shows it the same scene.
    const auto part = scene3d::CameraGraph(scene.Graph(), scene.Node(camera));
    const auto seen = scene3d::SceneOf(scene.Graph(), scene.Node(camera), signals);
    CHECK(scene3d::SceneOf(part, *part.Find(camera), signals) == seen);
    return seen;
}

} // namespace

TEST_CASE("materials: an object has its Material's settings, or plain grey with none", "[scene3d]")
{
    test::NodeScene scene;
    const std::string box = scene.Add(NodeType::Box);
    CHECK(SeenThrough(scene, box).objects.at(0).material == scene3d::Material{});

    const std::string painted =
        Paint(scene, box, {.red = 0.1f, .green = 0.2f, .blue = 0.3f, .glow = 2.f, .unlit = true});
    CHECK(SeenThrough(scene, painted).objects.at(0).material ==
          scene3d::Material{.colour = {0.1f, 0.2f, 0.3f}, .glow = 2.f, .unlit = true});
}

TEST_CASE("materials: the Material nearest an object wins, with a Transform between them or not",
          "[scene3d]")
{
    test::NodeScene scene;
    const std::string red = Paint(scene, scene.Add(NodeType::Box), kRed);
    const std::string moved = Through(scene, NodeType::Transform, red);

    CHECK(SeenThrough(scene, Paint(scene, red, kBlue)).objects.at(0).material.colour ==
          Vec3{1.f, 0.f, 0.f});
    CHECK(SeenThrough(scene, Paint(scene, moved, kBlue)).objects.at(0).material.colour ==
          Vec3{1.f, 0.f, 0.f});
}

TEST_CASE("materials: one paints all the joined objects without their own, and leaves lights",
          "[scene3d]")
{
    test::NodeScene scene;
    const std::string join = scene.Add(NodeType::JoinObjects);
    const std::string box = scene.Add(NodeType::Box);
    const std::string light = scene.Add(NodeType::Light);
    REQUIRE(model::Connect(scene.Graph(), Paint(scene, box, kRed), join, 0));
    REQUIRE(model::Connect(scene.Graph(), box, join, 1)); // the same Box, unpainted
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Sphere), join, 2));
    REQUIRE(model::Connect(scene.Graph(), light, join, 3));

    const auto seen = SeenThrough(scene, Paint(scene, join, kBlue));
    REQUIRE(seen.objects.size() == 3);
    CHECK(seen.objects[0].material.colour == Vec3{1.f, 0.f, 0.f});
    CHECK(seen.objects[1].material.colour == Vec3{0.f, 0.f, 1.f});
    CHECK(seen.objects[2].material.colour == Vec3{0.f, 0.f, 1.f});

    REQUIRE(seen.lights.size() == 1);
    CHECK(seen.lights[0].nodeId == light);
    CHECK(seen.lights[0].colour == Vec3{1.f, 1.f, 1.f});
}

TEST_CASE("materials: an object made by a field takes only the colour", "[scene3d]")
{
    test::NodeScene scene;
    const std::string shape = scene.Add(NodeType::FieldShape);
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Noise), shape, 0));

    const std::string painted = Paint(scene, shape, {.red = 0.1f, .glow = 2.f, .unlit = true});
    const auto colour = SeenThrough(scene, Paint(scene, scene.Add(NodeType::Box), {.red = 0.1f}))
                            .objects.at(0)
                            .material;
    CHECK(SeenThrough(scene, painted).objects.at(0).material == colour);
}

TEST_CASE("materials: a Number wire moves the glow and switches Unlit", "[scene3d]")
{
    test::NodeScene scene;
    const std::string material = Paint(scene, scene.Add(NodeType::Box), {});
    const std::string lfo = scene.Add(NodeType::Lfo);
    for (const char* setting : {"glow", "unlit"})
    {
        const int param = model::ParamIndex(scene.Node(material), setting);
        REQUIRE(model::Connect(scene.Graph(), lfo, material,
                               model::ParamInput(scene.Node(material), param)));
    }

    const auto high = SeenThrough(scene, material, {{lfo, 1.f}});
    CHECK(high.objects.at(0).material.glow > 0.f);
    CHECK(high.objects.at(0).material.unlit);
    CHECK_FALSE(SeenThrough(scene, material, {{lfo, 0.f}}).objects.at(0).material.unlit);
}

TEST_CASE("materials: Particles keep their own colours, beside a shape that's painted",
          "[scene3d]")
{
    test::NodeScene scene;
    const std::string join = Through(scene, NodeType::JoinObjects, scene.Add(NodeType::Particles));
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Box), join, 1));

    const auto seen = SeenThrough(scene, Paint(scene, join, kRed));
    REQUIRE(seen.objects.size() == 2);
    CHECK(seen.objects[0].particles);
    CHECK(seen.objects[0].material == scene3d::Material{});
    CHECK(seen.objects[1].material.colour == Vec3{1.f, 0.f, 0.f});
}
