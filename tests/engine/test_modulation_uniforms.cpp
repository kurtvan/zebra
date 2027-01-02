// A setting a Number wire can move is a uniform, never written into shader text: moving it must not recompile
// a shader. This walks every node type (so a new one is covered by itself), builds a scene that makes the
// node's shader text, and checks that changing each wireable setting, and wiring or modulating it, leaves
// every shader text of the scene exactly as it was. Shader text is what the lanes cache programs by.

#include "engine/RenderPlan.hpp"
#include "field/FieldCompiler.hpp"
#include "model/Graph.hpp"
#include "model/Groups.hpp"
#include "model/nodes/IsfShaderNode.hpp"
#include "model/nodes/NodeDef.hpp"
#include "scene3d/ParticlePush.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

using namespace gv;
using model::Graph;
using model::NodeType;
using model::PortKind;

namespace {

const std::filesystem::path kIsfFixtures = std::filesystem::path(GV_TEST_FIXTURES_DIR) / "isf";

/// Settings that do recompile a shader today, as "<json type>.<param name>", each with the reason. Empty:
/// there are none. Don't add to it without a ticket to turn the setting into a uniform.
const std::set<std::string> kKnownRecompiles = {};

/// One scene to test: a graph that draws the node under test, and the node's id.
struct Host {
    Graph graph;
    std::string node;
};

auto Feeder(NodeType type, PortKind kind) -> NodeType
{
    switch (kind)
    {
        case PortKind::Picture:
            return NodeType::VideoSource;
        case PortKind::Field:
            return NodeType::Noise;
        case PortKind::Scene3D:
            return NodeType::Box;
        case PortKind::Audio:
            return NodeType::AudioIn;
        case PortKind::Number:
            return NodeType::Constant;
    }
    return type;
}

/// Wires something into every ordinary input of `node`, so it makes its shader text.
void FeedInputs(Graph& graph, const std::string& node)
{
    const model::NodeDef& def = model::Def(graph.Find(node)->type);

    if (!def.inputCount)
        return;

    const int inputs = def.inputCount(*graph.Find(node));

    for (int input = 0; input < inputs; ++input)
    {
        const PortKind kind = def.inputKind(*graph.Find(node), input);
        const std::string feeder = model::AddNode(graph, Feeder(def.type, kind), 0.f, 0.f);
        model::Connect(graph, feeder, node, input);
    }
}

/// Wires `node`'s output on to the viewport, through whatever turns it into a picture.
void DrawToViewport(Graph& graph, const std::string& node)
{
    const auto kind = model::OutputKind(*graph.Find(node));

    if (!kind || *kind == PortKind::Number || *kind == PortKind::Audio)
        return;

    std::string last = node;

    if (*kind == PortKind::Field)
    {
        last = model::AddNode(graph, NodeType::DrawField, 0.f, 0.f);
        model::Connect(graph, node, last, 0);
    }
    else if (*kind == PortKind::Scene3D)
    {
        last = model::AddNode(graph, NodeType::Camera, 0.f, 0.f);
        model::Connect(graph, node, last, 0);
    }

    model::Connect(graph, last, "viewport", 0);
}

auto BuildHost(NodeType type, const std::filesystem::path& isfFile = {}) -> Host
{
    Host host;
    model::AddNode(host.graph, NodeType::Viewport, 0.f, 0.f);
    host.node = model::AddNode(host.graph, type, 0.f, 0.f);

    if (!isfFile.empty())
        model::ParamsOf<model::IsfShaderParams>(*host.graph.Find(host.node)).path = isfFile;

    model::FollowWires(host.graph);
    FeedInputs(host.graph, host.node);
    DrawToViewport(host.graph, host.node);
    model::FollowWires(host.graph);
    return host;
}

void CollectStepTexts(const std::vector<engine::VideoStep>& steps, std::set<std::string>& texts)
{
    for (const auto& step : steps)
    {
        for (const auto& effect : step.effects)
            texts.insert(std::string("effect ") + model::Def(effect.type).shader);

        if (step.isf)
            texts.insert("isf " + step.isf->path.string() + "\n" + step.isf->shader->glsl);

        if (step.camera && !step.camera->scene.surfacesGlsl.empty())
            texts.insert("camera " + step.camera->scene.surfacesGlsl);

        if (step.camera)
        {
            for (const auto& stream : step.camera->scene.particles)
            {
                if (stream.push)
                    texts.insert("push " + scene3d::PushGlsl(stream.push->program));
            }
        }

        if (step.field)
            texts.insert(std::string(step.field->terrain ? "terrain " : "picture ") +
                         step.field->function);

        if (step.push)
            texts.insert("push picture " + step.push->function);
    }
}

void CollectPlanTexts(const engine::LanePlan& plan, std::set<std::string>& texts)
{
    for (const auto& branch : plan.branches)
        CollectStepTexts(branch.steps, texts);

    for (const auto& feed : plan.feeds)
        CollectStepTexts(feed.steps, texts);

    CollectStepTexts(plan.after, texts);
}

/// Every shader text the scene needs, as the lanes would compile it: the field functions of every field
/// node, and what the plan's steps compile (effects, ISF files, Draw field and Raymarch shaders). When
/// `signals` is given, the plan's steps are first redone from them, as each frame does.
auto ShaderTexts(const Graph& graph, const model::SignalValues* signals = nullptr)
    -> std::set<std::string>
{
    std::set<std::string> texts;

    for (const auto& node : graph.nodes)
    {
        const auto kind = model::OutputKind(node);

        if (kind && *kind == PortKind::Field)
            texts.insert("field " + field::FunctionGlsl(field::Compile(graph, node.id), "f"));
    }

    auto plan = engine::LanePlanOf(engine::CompileProgram(graph), "scene");

    if (signals)
    {
        for (auto& branch : plan.branches)
            branch.steps = engine::Modulated(branch.steps, *signals);

        plan.after = engine::Modulated(plan.after, *signals);
    }

    CollectPlanTexts(plan, texts);
    return texts;
}

/// The values to try for a setting: both ends and the middle of its slider.
auto ValuesToTry(const model::ParamDef& def) -> std::vector<float>
{
    return {def.low, def.high, (def.low + def.high) * 0.5f};
}

void CheckSettingsStayUniforms(Host host)
{
    const model::Node& node = *host.graph.Find(host.node);
    const std::string type = model::Def(node.type).jsonName;
    const auto before = ShaderTexts(host.graph);
    const auto params = model::ParamsFor(node);

    for (int p = 0; p < static_cast<int>(params.size()); ++p)
    {
        const model::ParamDef& def = params[p];
        const std::string name = type + "." + def.name;

        if (def.lost || !def.set || kKnownRecompiles.contains(name))
            continue;

        INFO(name);

        for (float value : ValuesToTry(def))
        {
            Host changed = host;
            def.set(*changed.graph.Find(changed.node), def, value);
            CHECK(ShaderTexts(changed.graph) == before);
        }

        // Wired to a Number wire (an LFO), at both ends of its signal.
        Host wired = host;
        const std::string lfo = model::AddNode(wired.graph, NodeType::Lfo, 0.f, 0.f);
        const int input = model::ParamInput(*wired.graph.Find(wired.node), p);
        model::Connect(wired.graph, lfo, wired.node, input);
        model::FollowWires(wired.graph);

        CHECK(ShaderTexts(wired.graph) == before);

        for (float signal : {0.0f, 1.0f})
        {
            const model::SignalValues signals{{lfo, signal}};
            CHECK(ShaderTexts(wired.graph, &signals) == before);
        }
    }
}

/// BuildHost, with the node then put in a group that shows all its settings as sliders: the host's node is
/// the group.
auto BuildGroupedHost(NodeType type) -> Host
{
    Host host = BuildHost(type);
    const std::string inner = host.node;
    host.node = model::GroupNodes(host.graph, {inner});

    model::Node& group = *host.graph.Find(host.node);
    auto& settings = model::ParamsOf<model::GroupParams>(group).settings;
    settings.clear();
    for (const model::ParamDef& def : model::ParamsFor(*model::InnerNode(group, inner)))
        settings.push_back({inner, 0, {}, def.name});

    model::FollowWires(host.graph);
    return host;
}

} // namespace

TEST_CASE("a group's sliders move their inner settings as uniforms too", "[modulation]")
{
    for (NodeType type : {NodeType::Noise, NodeType::Contrast, NodeType::Raymarch})
    {
        INFO(model::Def(type).jsonName);
        const Host host = BuildGroupedHost(type);
        REQUIRE_FALSE(model::ParamsFor(*host.graph.Find(host.node)).empty());
        REQUIRE_FALSE(ShaderTexts(host.graph).empty());
        CheckSettingsStayUniforms(host);
    }
}

TEST_CASE("moving a setting a wire can move never changes any shader text, for every node type",
          "[modulation]")
{
    int tested = 0;

    for (int i = 0; i < model::kNodeTypeCount; ++i)
    {
        const NodeType type = static_cast<NodeType>(i);

        if (type == NodeType::Viewport)
            continue;

        INFO(model::Def(type).jsonName);

        if (type == NodeType::IsfShader)
        {
            for (const char* file : {"gradient.fs", "invert.fs"})
                CheckSettingsStayUniforms(BuildHost(type, kIsfFixtures / file));
        }
        else
        {
            CheckSettingsStayUniforms(BuildHost(type));
        }

        ++tested;
    }

    CHECK(tested == model::kNodeTypeCount - 1);
}

TEST_CASE("the scenes this test builds do make shader text, so it can't pass by checking nothing",
          "[modulation]")
{
    for (NodeType type :
         {NodeType::Noise, NodeType::DrawField, NodeType::Raymarch, NodeType::FieldShape,
          NodeType::FieldGround, NodeType::Octaves, NodeType::FieldMath, NodeType::FieldSpace,
          NodeType::Contrast, NodeType::Particles, NodeType::PushPicture})
    {
        INFO(model::Def(type).jsonName);
        CHECK_FALSE(ShaderTexts(BuildHost(type).graph).empty());
    }

    const Host isf = BuildHost(NodeType::IsfShader, kIsfFixtures / "gradient.fs");
    CHECK_FALSE(ShaderTexts(isf.graph).empty());
}

TEST_CASE("a setting that does change shader text would be caught", "[modulation]")
{
    Host host = BuildHost(NodeType::Noise);
    const auto before = ShaderTexts(host.graph);

    model::ParamsOf<model::NoiseParams>(*host.graph.Find(host.node)).kind = model::NoiseKind::Value;

    CHECK(ShaderTexts(host.graph) != before);
}
