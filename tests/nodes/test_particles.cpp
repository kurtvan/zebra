// The Particles node: model/nodes/ParticlesNode.cpp, app/nodes/ParticlesNode.cpp.

#include "nodes/NodeTestKit.hpp"

#include "scene3d/Scene3d.hpp"

#include <algorithm>

using namespace gv;
using model::EmitShape;
using model::NodeType;
using model::ParticlesParams;

TEST_CASE("particles: a 3D object that a Camera takes, every slider modulatable",
          "[node:particles]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Particles);
    const std::string camera = scene.Add(NodeType::Camera);
    CHECK(id == "particles-1");
    CHECK(model::OutputKind(scene.Node(id)) == model::PortKind::Scene3D);
    CHECK_FALSE(model::Def(NodeType::Particles).glows); // it lights no other object
    CHECK(model::ParamsOf<ParticlesParams>(scene.Node(id)) == ParticlesParams{});

    REQUIRE(model::Connect(scene.Graph(), id, camera, 0));
    REQUIRE(model::Connect(scene.Graph(), camera, "viewport", 0));
    const std::string lfo = scene.Add(NodeType::Lfo);
    const int params = static_cast<int>(model::ParamsFor(scene.Node(id)).size());
    CHECK(params == 32);

    for (int param = 0; param < params; ++param)
        CHECK(model::Connect(scene.Graph(), lfo, id, model::ParamInput(scene.Node(id), param)));

    CHECK(model::ValidateGraph(scene.Graph()).empty());
}

TEST_CASE("particles: a Transform and a Join objects hand them on, settings and place",
          "[node:particles]")
{
    test::NodeScene scene;
    const std::string particles = scene.Add(NodeType::Particles, [](model::Node& node) {
        model::ParamsOf<ParticlesParams>(node).flow = 77.f;
    });
    const std::string transform = scene.Add(NodeType::Transform, [](model::Node& node) {
        model::ParamsOf<model::TransformParams>(node).moveX = 3.f;
    });
    const std::string join = scene.Add(NodeType::JoinObjects);
    const std::string camera = scene.Add(NodeType::Camera);
    REQUIRE(model::Connect(scene.Graph(), particles, transform, 0));
    REQUIRE(model::Connect(scene.Graph(), transform, join, 0));
    REQUIRE(model::Connect(scene.Graph(), particles, join, 1));
    REQUIRE(model::Connect(scene.Graph(), join, camera, 0));

    const auto seen = scene3d::SceneOf(scene.Graph(), scene.Node(camera));
    REQUIRE(seen.objects.size() == 2);
    for (const auto& object : seen.objects)
    {
        CHECK(object.nodeId == particles); // so they're one set of dots
        REQUIRE(object.particles.has_value());
        CHECK(object.particles->flow == 77.f);
    }
    CHECK(seen.objects[0].transform[12] == 3.f);
    CHECK(seen.objects[1].transform == scene3d::kIdentity);
}

TEST_CASE("particles: the starting shape's sizes show only when it has one", "[node:particles]")
{
    const auto shown = [](EmitShape shape) {
        model::Node node{.type = NodeType::Particles, .params = ParticlesParams{.shape = shape}};
        return std::ranges::count_if(model::ParamsFor(node), [&](const model::ParamDef& def) {
            return def.visible == nullptr || def.visible(node);
        });
    };
    CHECK(shown(EmitShape::Point) == 29);
    CHECK(shown(EmitShape::Box) == 32);
    CHECK(shown(EmitShape::Sphere) == 32);

    model::Node node{.type = NodeType::Particles, .params = ParticlesParams{}};
    const auto& choice = test::ControlById(NodeType::Particles, "##shape");
    choice.set(node, 2.0);
    CHECK(model::ParamsOf<ParticlesParams>(node).shape == EmitShape::Sphere);
    CHECK(choice.get(node) == 2.0);
}

TEST_CASE("particles: the node says how many are alive, and when that's the most it may have",
          "[node:particles]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Particles);
    test::FakeNodeContext context(scene);
    const auto alive = [&] {
        return test::ControlById(NodeType::Particles, "##alive").text(scene.Node(id), context);
    };
    CHECK(alive() == "Not playing");
    context.particlesAlive[id] = 0;
    CHECK(alive() == "0 alive");
    context.particlesAlive[id] = 12345;
    CHECK(alive() == "12,345 alive");
    context.particlesAlive[id] = 50000;
    CHECK(alive() == "50,000 alive: the most at once");

    // A wire moves the most: the slider no longer says when it's reached.
    const std::string lfo = scene.Add(NodeType::Lfo);
    const int most = model::ParamIndex(scene.Node(id), "mostAtOnce");
    REQUIRE(model::Connect(scene.Graph(), lfo, id, model::ParamInput(scene.Node(id), most)));
    CHECK(alive() == "50,000 alive");
}

TEST_CASE("particles: every slider is on the node once, under a heading", "[node:particles]")
{
    std::vector<int> rows;
    for (const app::Control* row :
         test::ControlsOf(NodeType::Particles, app::Control::Kind::Params))
        rows.push_back(row->param);

    REQUIRE(rows.size() == model::Def(NodeType::Particles).params.size());
    for (size_t i = 0; i < rows.size(); ++i)
        CHECK(rows[i] == static_cast<int>(i));

    // The count of those alive, and four headings.
    CHECK(test::ControlsOf(NodeType::Particles, app::Control::Kind::Text).size() == 5);
}

TEST_CASE("particles: its settings and seed are saved and read back; bad ones are reported",
          "[node:particles]")
{
    // Each setting its own value, so one saved under another's name shows.
    model::Node node{.id = "particles-1", .type = NodeType::Particles, .params = ParticlesParams{}};
    model::ParamsOf<ParticlesParams>(node).shape = EmitShape::Sphere;
    float share = 0.1f;
    for (const model::ParamDef& def : model::ParamsFor(node))
    {
        def.set(node, def, def.integer ? 7.f : def.low + (def.high - def.low) * share);
        share += 0.02f;
    }
    CHECK(test::RoundTrip(node) == node);

    const auto [read, issues] = test::ReadNode(NodeType::Particles, {{"shape", "cloud"}});
    CHECK(issues.size() == 1);
    CHECK(model::ParamsOf<ParticlesParams>(read) == ParticlesParams{});

    const auto errors = test::ParamErrors(NodeType::Particles, [](model::Node& n) {
        auto& params = model::ParamsOf<ParticlesParams>(n);
        params.life = 0.f;
        params.seed = 10000.f;
    });
    CHECK(errors == std::vector<std::string>{"Particles: seed must be between 0 and 9999.",
                                             "Particles: life must be between 0.1 and 60."});
}
