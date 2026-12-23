// Grouping and ungrouping (model/GroupEdits.cpp) and the flat graph (model/GroupFlatten.cpp). The Group
// node itself: tests/nodes/test_group.cpp.

#include "nodes/NodeTestKit.hpp"

#include "field/FieldCompiler.hpp"
#include "model/Groups.hpp"

#include <algorithm>

using namespace gv;
using model::GroupParams;
using model::GroupPort;
using model::NodeType;
using model::PortKind;

namespace {

/// `graph` with its nodes in id order and every position 0: grouping keeps neither exactly.
auto Placeless(model::Graph graph) -> model::Graph
{
    for (auto& node : graph.nodes)
        node.x = node.y = 0.f;
    std::ranges::sort(graph.nodes, {}, &model::Node::id);
    return graph;
}

/// video -> contrast -> opacity -> preset -> viewport, with an LFO moving the contrast at depth 0.5, and
/// the preset hearing an Audio In.
struct Chain {
    Chain()
    {
        video = scene.Add(NodeType::VideoSource);
        contrast =
            scene.Add(NodeType::Contrast, [](model::Node& n) { n.depths["contrast"] = 0.5f; });
        opacity = scene.Add(NodeType::Opacity);
        lfo = scene.Add(NodeType::Lfo);
        preset = model::AddPreset(scene.Graph(), 0.f, 0.f);

        auto& graph = scene.Graph();
        model::Connect(graph, video, contrast, 0);
        model::Connect(graph, contrast, opacity, 0);
        model::Connect(graph, opacity, preset, 0);
        model::Connect(graph, preset, "viewport", 0);
        model::Connect(graph, lfo, contrast, model::ParamInput(scene.Node(contrast), 0));
        REQUIRE(test::Messages(model::ValidateGraph(graph)).empty());
    }

    auto Group(const std::vector<std::string>& ids) -> std::string
    {
        const std::string group = model::GroupNodes(scene.Graph(), ids);
        REQUIRE_FALSE(group.empty());
        return group;
    }

    test::NodeScene scene;
    std::string video, contrast, opacity, lfo, preset;
};

} // namespace

TEST_CASE("grouping: grouping then ungrouping gives back the same graph", "[group-edits]")
{
    Chain chain;
    const model::Graph before = chain.scene.Graph();

    for (const auto& ids : std::vector<std::vector<std::string>>{
             {chain.contrast, chain.opacity},
             {chain.video, chain.contrast},
             {chain.lfo, chain.contrast, chain.opacity, chain.preset},
             {chain.opacity}})
    {
        model::Graph graph = before;
        const std::string group = model::GroupNodes(graph, ids);
        REQUIRE_FALSE(group.empty());
        CHECK(graph.nodes.size() == before.nodes.size() - ids.size() + 1);
        CHECK(test::Messages(model::ValidateGraph(graph)).empty());

        const auto back = model::UngroupNode(graph, group);
        CHECK(back.size() == ids.size());
        CHECK(Placeless(graph) == Placeless(before));
    }
}

TEST_CASE("grouping: a pin for each wire across its edge, and the wires go to the group",
          "[group-edits]")
{
    Chain chain;
    const std::string group = chain.Group({chain.contrast, chain.opacity});
    const model::Graph& graph = chain.scene.Graph();
    const model::Node& node = chain.scene.Node(group);
    const auto& params = model::ParamsOf<GroupParams>(node);

    CHECK(params.inputs == std::vector<GroupPort>{{chain.contrast, 0}});
    CHECK(params.outputs == std::vector<GroupPort>{{chain.opacity, 0}});
    CHECK(params.settings == std::vector<GroupPort>{{chain.contrast, 0, {}, "contrast"}});
    CHECK(params.inner->nodes.size() == 2);
    CHECK(params.inner->wires.size() == 1);

    // Its pins carry what the inner ports carry; the slider is a param with its own modulation input.
    CHECK(model::InputCount(node) == 2);
    CHECK(model::InputKind(node, 0) == PortKind::Picture);
    CHECK(model::OutputKind(node) == PortKind::Picture);
    REQUIRE(model::ParamsFor(node).size() == 1);
    CHECK(std::string(model::ParamsFor(node)[0].name) == chain.contrast + ".contrast");

    CHECK(graph.Upstream(group, 0)->id == chain.video);
    CHECK(graph.Upstream(chain.preset, 0)->id == group);
    const model::Wire* lfoWire = graph.WireInto(group, model::ParamInput(node, 0));
    REQUIRE(lfoWire != nullptr);
    CHECK(lfoWire->fromNode == chain.lfo);
    CHECK(lfoWire->param == chain.contrast + ".contrast");

    // The slider's depth is the group's now.
    CHECK(node.depths.at(chain.contrast + ".contrast") == 0.5f);
    CHECK(params.inner->Find(chain.contrast)->depths.empty());
}

TEST_CASE("grouping: an output wired to several nodes is one pin", "[group-edits]")
{
    Chain chain;
    const std::string opacity2 = chain.scene.Add(NodeType::Opacity);
    model::Connect(chain.scene.Graph(), chain.contrast, opacity2, 0);

    const std::string group = chain.Group({chain.video, chain.contrast});
    const auto& params = model::ParamsOf<GroupParams>(chain.scene.Node(group));

    CHECK(params.outputs == std::vector<GroupPort>{{chain.contrast, 0}});
    CHECK(chain.scene.Graph().Upstream(chain.opacity, 0)->id == group);
    CHECK(chain.scene.Graph().Upstream(opacity2, 0)->id == group);
}

TEST_CASE("grouping: the viewport, missing nodes and nothing at all are refused", "[group-edits]")
{
    Chain chain;
    const model::Graph before = chain.scene.Graph();

    CHECK_FALSE(model::CanGroup(before, {chain.preset, "viewport"}));
    CHECK_FALSE(model::CanGroup(before, {chain.preset, "nowhere"}));
    CHECK_FALSE(model::CanGroup(before, {}));
    CHECK(model::GroupNodes(chain.scene.Graph(), {chain.preset, "viewport"}).empty());
    CHECK(chain.scene.Graph() == before);
    CHECK(model::UngroupNode(chain.scene.Graph(), chain.preset).empty());
}

TEST_CASE("grouping: flattened, it's the graph it was made from", "[group-edits]")
{
    Chain chain;
    const model::Graph before = chain.scene.Graph();
    const std::string group = chain.Group({chain.contrast, chain.opacity, chain.lfo});

    CHECK(model::HasGroups(chain.scene.Graph()));
    CHECK(Placeless(model::Flatten(chain.scene.Graph())) == Placeless(before));

    const auto flat = model::FlattenGroups(chain.scene.Graph());
    CHECK(flat.origin.at(chain.contrast) == group);
    CHECK(flat.origin.at(chain.video) == chain.video);
}

TEST_CASE("grouping: a nested group flattens too, and a taken id inside is renamed",
          "[group-edits]")
{
    Chain chain;
    const model::Graph before = chain.scene.Graph();
    const std::string inner = chain.Group({chain.contrast, chain.opacity});
    const std::string outer = chain.Group({chain.video, inner});
    CHECK(test::Messages(model::ValidateGraph(chain.scene.Graph())).empty());
    CHECK(Placeless(model::Flatten(chain.scene.Graph())) == Placeless(before));

    // A copy of the group: its inner nodes' ids are taken by the first's, so they're renamed.
    auto copies = model::DuplicateNodes(chain.scene.Graph(), {outer}, 0.f, 300.f);
    REQUIRE(copies.size() == 1);
    const model::Graph flat = model::Flatten(chain.scene.Graph());
    CHECK(flat.Find(copies[0] + "/" + chain.contrast) != nullptr);
    CHECK(test::Messages(model::ValidateGraph(chain.scene.Graph())).empty());
}

TEST_CASE("grouping: an inner node's errors are put on the group", "[group-edits]")
{
    Chain chain;
    const std::string group = chain.Group({chain.contrast, chain.opacity});
    model::ParamsOf<model::ContrastParams>(
        *model::InnerNode(chain.scene.Node(group), chain.contrast))
        .contrast = -1.f;

    const auto errors = model::ValidateGraph(chain.scene.Graph());
    REQUIRE(errors.size() == 1);
    CHECK(errors[0].nodeId == group);
    CHECK(errors[0].message.starts_with("Contrast"));

    // A pin that leads nowhere.
    model::ParamsOf<GroupParams>(chain.scene.Node(group)).outputs[0].node = "gone";
    CHECK(std::ranges::count(test::Messages(model::ValidateGraph(chain.scene.Graph())),
                             "Group: an output leads to \"gone\", which isn't inside it.") == 1);
}

TEST_CASE("grouping: a Number output's value is its inner node's", "[group-edits]")
{
    Chain chain;
    const std::string group = chain.Group({chain.lfo});
    const model::SignalInputs inputs{.seconds = 0.3};

    const auto grouped = model::EvaluateSignals(chain.scene.Graph(), inputs);
    const auto flat = model::EvaluateSignals(model::Flatten(chain.scene.Graph()), inputs);
    REQUIRE(flat.contains(chain.lfo));
    CHECK(grouped.at(group) == flat.at(chain.lfo));
    CHECK(model::FlatOutput(chain.scene.Graph(), group, 0) == std::pair{chain.lfo, 0});
}

TEST_CASE("grouping: flattened, a wire into a group's slider moves the inner setting, at the "
          "group's depth",
          "[group-edits]")
{
    Chain chain;
    const std::string group = chain.Group({chain.contrast, chain.opacity});
    model::Node& node = chain.scene.Node(group);
    node.depths[model::ParamsFor(node)[0].name] = -0.25f;

    const model::Graph flat = model::Flatten(chain.scene.Graph());
    const model::Node* contrast = flat.Find(chain.contrast);
    REQUIRE(contrast != nullptr);
    const model::Wire* wire = flat.WireInto(chain.contrast, model::ParamInput(*contrast, 0));
    REQUIRE(wire != nullptr);
    CHECK(wire->fromNode == chain.lfo);
    CHECK(wire->param == "contrast");
    CHECK(contrast->depths.at("contrast") == -0.25f);
}

TEST_CASE("grouping: a scene's presets and videos inside groups are still the scene's",
          "[group-edits]")
{
    Chain chain;
    model::Scene& scene = chain.scene.performance.scenes[0];
    scene.Refresh();
    const auto entries = scene.entries;
    const auto presets = model::PresetsOf(scene.graph);

    chain.Group({chain.video, chain.contrast, chain.opacity, chain.preset});
    scene.Refresh();

    REQUIRE(scene.entries.size() == 1);
    CHECK(scene.entries[0].node == entries[0].node);
    CHECK(scene.entries[0].path == entries[0].path);
    auto behind = scene.entries[0].nodes; // reached in another order: the wires are
    auto behindBefore = entries[0].nodes;
    std::ranges::sort(behind);
    std::ranges::sort(behindBefore);
    CHECK(behind == behindBefore);
    CHECK(model::PresetsOf(scene.graph) == presets);
    CHECK(model::FlattenScenes(chain.scene.performance).scenes[0].graph ==
          model::Flatten(scene.graph));
}

TEST_CASE("grouping: a group's field output compiles to its inner node's field", "[group-edits]")
{
    test::NodeScene scene;
    const std::string noise = scene.Add(NodeType::Noise);
    const std::string draw = scene.Add(NodeType::DrawField);
    model::Connect(scene.Graph(), noise, draw, 0);
    const std::string before = field::FunctionGlsl(field::Compile(scene.Graph(), draw), "f");

    const std::string group = model::GroupNodes(scene.Graph(), {noise});
    REQUIRE_FALSE(group.empty());

    CHECK(field::FunctionGlsl(field::Compile(scene.Graph(), draw), "f") == before);
    CHECK(field::FunctionGlsl(field::Compile(scene.Graph(), group), "f") ==
          field::FunctionGlsl(field::Compile(scene.Graph(), noise), "f"));
}


TEST_CASE("grouping: an inner setting shown as a slider takes its depth along, and gives it back",
          "[group-edits]")
{
    Chain chain;
    const std::string group = chain.Group({chain.contrast, chain.opacity});
    model::Node& node = chain.scene.Node(group);
    model::InnerNode(node, chain.opacity)->depths["opacity"] = 0.75f;

    CHECK(model::ShowSetting(node, chain.opacity, "opacity"));
    CHECK_FALSE(model::ShowSetting(node, chain.opacity, "opacity")); // shown already
    CHECK_FALSE(model::ShowSetting(node, chain.opacity, "nothing"));
    CHECK_FALSE(model::ShowSetting(node, "nowhere", "opacity"));
    CHECK(node.depths.at(chain.opacity + ".opacity") == 0.75f);
    CHECK(model::InnerNode(node, chain.opacity)->depths.empty());
    CHECK(model::ParamsFor(node).size() == 2);

    // Hiding the contrast's slider drops the LFO's wire into it, and gives its depth back.
    CHECK(model::HideSetting(node, chain.contrast, "contrast"));
    CHECK_FALSE(model::HideSetting(node, chain.contrast, "contrast"));
    model::FollowWires(chain.scene.Graph());
    const model::Node& after = chain.scene.Node(group);
    CHECK(model::InnerNode(after, chain.contrast)->depths.at("contrast") == 0.5f);
    CHECK(std::ranges::none_of(chain.scene.Graph().wires, [&](const model::Wire& wire) {
        return wire.fromNode == chain.lfo;
    }));
    CHECK(test::Messages(model::ValidateGraph(chain.scene.Graph())).empty());
}
