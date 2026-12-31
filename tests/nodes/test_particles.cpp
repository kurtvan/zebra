// The Particles node: model/nodes/ParticlesNode.cpp, app/nodes/ParticlesNode.cpp.

#include "nodes/NodeTestKit.hpp"

#include "engine/RenderPlan.hpp"
#include "scene3d/Scene3d.hpp"

#include <algorithm>
#include <cmath>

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
    CHECK(params == 35);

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
    CHECK(shown(EmitShape::Point) == 31);
    CHECK(shown(EmitShape::Box) == 34);
    CHECK(shown(EmitShape::Sphere) == 34);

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

TEST_CASE("particles: every slider is on the node once, and most fold away", "[node:particles]")
{
    std::vector<int> rows;
    for (const app::Control* row :
         test::ControlsOf(NodeType::Particles, app::Control::Kind::Params))
        rows.push_back(row->param);

    REQUIRE(rows.size() == model::Def(NodeType::Particles).params.size());
    for (size_t i = 0; i < rows.size(); ++i)
        CHECK(rows[i] == static_cast<int>(i));

    // The count of those alive, and the heading over the push.
    CHECK(test::ControlsOf(NodeType::Particles, app::Control::Kind::Text).size() == 2);
}

TEST_CASE("particles: its settings and seed are saved and read back; bad ones are reported",
          "[node:particles]")
{
    // Each setting its own value, so one saved under another's name shows.
    model::Node node{.id = "particles-1", .type = NodeType::Particles, .params = ParticlesParams{}};
    model::ParamsOf<ParticlesParams>(node).shape = EmitShape::Sphere;
    model::ParamsOf<ParticlesParams>(node).pushMode = model::PushMode::Swirl;
    float share = 0.1f;
    for (const model::ParamDef& def : model::ParamsFor(node))
    {
        if (def.kind == model::ParamKind::Event)
            continue; // nothing to save

        def.set(node, def, def.integer ? 7.f : def.low + (def.high - def.low) * share);
        share += 0.02f;
    }
    CHECK(test::RoundTrip(node) == node);

    const auto [read, issues] =
        test::ReadNode(NodeType::Particles, {{"shape", "cloud"}, {"pushMode", "up"}});
    CHECK(issues.size() == 2);
    CHECK(model::ParamsOf<ParticlesParams>(read) == ParticlesParams{});

    const auto errors = test::ParamErrors(NodeType::Particles, [](model::Node& n) {
        auto& params = model::ParamsOf<ParticlesParams>(n);
        params.life = 0.f;
        params.seed = 10000.f;
    });
    CHECK(errors == std::vector<std::string>{"Particles: seed must be between 0 and 9999.",
                                             "Particles: life must be between 0.1 and 60."});
}

namespace {

/// A Particles node seen by a Camera on the viewport.
struct SeenParticles {
    SeenParticles()
    {
        id = scene.Add(NodeType::Particles);
        camera = scene.Add(NodeType::Camera);
        Wire(id, camera, 0);
        Wire(camera, "viewport", 0);
    }
    void Wire(const std::string& from, const std::string& to, int input)
    {
        REQUIRE(model::Connect(scene.Graph(), from, to, input));
    }
    void WireSetting(const std::string& from, const char* setting)
    {
        const int param = model::ParamIndex(scene.Node(id), setting);
        Wire(from, id, model::ParamInput(scene.Node(id), param));
    }
    auto Settings() -> ParticlesParams&
    {
        return model::ParamsOf<ParticlesParams>(scene.Node(id));
    }
    /// What the graph's rules say about wiring `from` into Emit from.
    auto RefusalOf(const std::string& from) -> std::vector<std::string>
    {
        return test::Messages(model::ConnectErrors(scene.Graph(), from, id, model::kEmitFromInput));
    }

    test::NodeScene scene;
    std::string id, camera;
};

/// The burst of the one Particles node `steps` see, once redone from the signals.
template<typename... Signals>
auto BurstOf(const std::vector<engine::VideoStep>& steps, const Signals&... signals) -> int
{
    return engine::Modulated(steps, signals...).at(0).camera->scene.particles.at(0).burst;
}

} // namespace

TEST_CASE("particles: they come off the objects wired in, where those are now, which aren't drawn",
          "[node:particles]")
{
    SeenParticles seen;
    const std::string sphere = seen.scene.Add(NodeType::Sphere);
    const std::string material = seen.scene.Add(NodeType::Material);
    const std::string transform = seen.scene.Add(NodeType::Transform);
    const std::string join = seen.scene.Add(NodeType::JoinObjects);
    const std::string lfo = seen.scene.Add(NodeType::Lfo);
    seen.Wire(sphere, material, 0);
    seen.Wire(material, transform, 0);
    seen.Wire(transform, join, 0);
    seen.Wire(seen.scene.Add(NodeType::Box), join, 1);
    seen.Wire(join, seen.id, model::kEmitFromInput);
    const int moveX = model::ParamIndex(seen.scene.Node(transform), "moveX");
    seen.Wire(lfo, transform, model::ParamInput(seen.scene.Node(transform), moveX));
    CHECK(model::ValidateGraph(seen.scene.Graph()).empty());

    // The Camera's own part of the graph is enough, and its objects are the dots alone.
    const auto part = scene3d::CameraGraph(seen.scene.Graph(), seen.scene.Node(seen.camera));
    const auto placed = [&](float signal) {
        return scene3d::SceneOf(part, *part.Find(seen.camera), {{lfo, signal}});
    };
    const auto drawn = placed(0.5f);
    CHECK(drawn.objects.size() == 1);
    REQUIRE(drawn.particles.size() == 1);
    CHECK(drawn.particles[0].nodeId == seen.id);
    REQUIRE(drawn.particles[0].emitsFrom.size() == 2);
    CHECK(drawn.particles[0].emitsFrom[0].nodeId == sphere);
    CHECK(drawn.particles[0].emitsFrom[1].kind == NodeType::Box);
    CHECK(placed(1.f).particles[0].emitsFrom[0].transform[12] >
          drawn.particles[0].emitsFrom[0].transform[12]);

    seen.Wire(sphere, seen.camera, 1);
    CHECK(scene3d::SceneOf(seen.scene.Graph(), seen.scene.Node(seen.camera)).objects.size() == 2);
}

TEST_CASE("particles: a Light, a field object or other particles can't be emitted from",
          "[node:particles]")
{
    SeenParticles seen;
    CHECK(seen.RefusalOf(seen.scene.Add(NodeType::Torus)).empty());

    for (const NodeType type :
         {NodeType::Light, NodeType::FieldShape, NodeType::FieldGround, NodeType::Particles})
    {
        // Straight in, and through a Join objects with a Box.
        const std::string object = seen.scene.Add(type);
        const std::string join = seen.scene.Add(NodeType::JoinObjects);
        seen.Wire(seen.scene.Add(NodeType::Box), join, 0);
        seen.Wire(object, join, 1);
        const std::vector<std::string> refusal{
            "Particles: they can't come off a \"" + model::Label(seen.scene.Node(object)) +
            "\". Wire a Box, Sphere, Plane or Torus into Emit from."};
        CHECK(seen.RefusalOf(object) == refusal);
        CHECK(seen.RefusalOf(join) == refusal);
    }
}

TEST_CASE("particles: one burst each time the signal turns on, as many as its size says then",
          "[node:particles]")
{
    SeenParticles seen;
    const std::string beat = seen.scene.Add(NodeType::Beat);
    const std::string lfo = seen.scene.Add(NodeType::Lfo);
    seen.Settings().burstSize = 1000.f;
    seen.WireSetting(beat, "burst");
    const auto plan = engine::LanePlanOf(engine::CompileProgram(seen.scene.Graph()), {});
    const auto& steps = plan.branches.at(0).steps;
    REQUIRE(engine::HasModulations(steps));

    std::vector<int> bursts;
    model::SignalValues before;
    for (const float pulse : {0.f, 1.f, 0.8f, 0.6f, 0.2f, 0.f, 0.5f, 0.f})
    {
        const model::SignalValues now{{beat, pulse}};
        bursts.push_back(BurstOf(steps, now, &before));
        before = now;
    }
    CHECK(bursts == std::vector<int>{0, 1000, 0, 0, 0, 0, 1000, 0});
    CHECK(BurstOf(steps, model::SignalValues{{beat, 1.f}}) == 0); // no frame before: nothing turned

    // Two pulses in ticks that were never drawn, the second as the size was higher.
    seen.WireSetting(lfo, "burstSize");
    const auto sized = engine::LanePlanOf(engine::CompileProgram(seen.scene.Graph()), {});
    const std::vector<model::SignalValues> missed{{{beat, 1.f}, {lfo, 0.5f}},
                                                  {{beat, 0.f}, {lfo, 0.5f}},
                                                  {{beat, 1.f}, {lfo, 1.f}}};
    const model::SignalValues now{{beat, 0.f}, {lfo, 0.f}};
    const int most = static_cast<int>(std::lround(model::Modulate(
        seen.scene.Node(seen.id), model::ParamIndex(seen.scene.Node(seen.id), "burstSize"), 1.f)));
    CHECK(most > 1000);
    CHECK(BurstOf(sized.branches.at(0).steps, now, &before, missed) == 1000 + most);
}

TEST_CASE("particles: with an object wired in, the starting shape's rows go unless they're wired",
          "[node:particles]")
{
    SeenParticles seen;
    test::FakeNodeContext context(seen.scene);
    context.everyFoldOpen = true;
    const auto rows = [&] { return app::NodeControls(seen.scene.Node(seen.id), context).size(); };
    const size_t all = rows();

    seen.Wire(seen.scene.Add(NodeType::Sphere), seen.id, model::kEmitFromInput);
    CHECK(rows() == all - 7); // the shape, its place and its size
    seen.WireSetting(seen.scene.Add(NodeType::Lfo), "positionY");
    CHECK(rows() == all - 6);
}

TEST_CASE("particles: a field wired into Push pushes them, its settings live, where they're drawn",
          "[node:particles]")
{
    SeenParticles seen;
    const std::string noise = seen.scene.Add(NodeType::Noise);
    const std::string lfo = seen.scene.Add(NodeType::Lfo);
    const std::string transform = seen.scene.Add(NodeType::Transform, [](model::Node& node) {
        model::ParamsOf<model::TransformParams>(node).moveX = 3.f;
    });
    seen.Wire(noise, seen.id, model::kPushInput);
    const int scale = model::ParamIndex(seen.scene.Node(noise), "scale");
    seen.Wire(lfo, noise, model::ParamInput(seen.scene.Node(noise), scale));
    seen.Wire(seen.id, transform, 0);
    seen.Wire(transform, seen.camera, 0);

    const auto plan = engine::LanePlanOf(engine::CompileProgram(seen.scene.Graph()), {});
    const auto pushAt = [&](float signal) {
        const model::SignalValues signals{{lfo, signal}};
        const auto steps = engine::Modulated(plan.branches.at(0).steps, signals);
        return steps.at(0).camera->scene.particles.at(0).push;
    };
    const auto low = pushAt(0.f), high = pushAt(1.f);
    REQUIRE((low && high));
    CHECK(low->program == high->program); // the same shader
    CHECK(low->uniforms != high->uniforms);
    CHECK(low->place[12] == 3.f); // the field is read where the Transform puts them
}

TEST_CASE("particles: a field wired into Where reaches the scene, its settings live, no shader",
          "[node:particles]")
{
    SeenParticles seen;
    const std::string noise = seen.scene.Add(NodeType::Noise);
    const std::string lfo = seen.scene.Add(NodeType::Lfo);
    seen.Wire(noise, seen.id, model::kWhereInput);
    const int scale = model::ParamIndex(seen.scene.Node(noise), "scale");
    seen.Wire(lfo, noise, model::ParamInput(seen.scene.Node(noise), scale));
    seen.Wire(seen.id, seen.camera, 0);

    const auto plan = engine::LanePlanOf(engine::CompileProgram(seen.scene.Graph()), {});
    const auto streamAt = [&](float signal) {
        const model::SignalValues signals{{lfo, signal}};
        const auto steps = engine::Modulated(plan.branches.at(0).steps, signals);
        return steps.at(0).camera->scene.particles.at(0);
    };
    const auto low = streamAt(0.f), high = streamAt(1.f);
    REQUIRE((low.where && high.where));
    CHECK_FALSE(low.push);
    CHECK(low.where->program == high.where->program);
    CHECK(low.where->uniforms != high.where->uniforms);
}

TEST_CASE("particles: the push's rows show with a field to push them, or a wire in its amount",
          "[node:particles]")
{
    SeenParticles seen;
    test::FakeNodeContext context(seen.scene);
    const auto rows = [&] {
        const model::Node& node = seen.scene.Node(seen.id);
        return std::ranges::count_if(app::NodeControls(node, context), [&](const auto& control) {
            return control.visible == nullptr || control.visible(node);
        });
    };
    const auto unpushed = rows();
    seen.WireSetting(seen.scene.Add(NodeType::Lfo), "pushAmount");
    CHECK(rows() == unpushed + 1);
    seen.Wire(seen.scene.Add(NodeType::Noise), seen.id, model::kPushInput);
    CHECK(rows() == unpushed + 3); // the heading, which way and how hard
}
