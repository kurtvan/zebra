// The Group node: model/nodes/GroupNode.cpp, app/nodes/GroupNode.cpp. Grouping and ungrouping, and the flat
// graph: test_group_edits.cpp. Render plans of grouped scenes: test_render_plan.cpp.

#include "nodes/NodeTestKit.hpp"

#include "model/Groups.hpp"

using namespace gv;
using model::GroupParams;
using model::GroupPort;
using model::NodeType;
using model::PortKind;

namespace {

/// A group holding contrast-1 -> opacity-1, with an input pin into the contrast, an output pin from the
/// opacity, and the contrast's setting as a slider; and an LFO.
auto MakeGroup(test::NodeScene& scene) -> std::string
{
    test::NodeScene inside;
    const std::string contrast = inside.Add(NodeType::Contrast);
    const std::string opacity = inside.Add(NodeType::Opacity);
    model::Connect(inside.Graph(), contrast, opacity, 0);
    std::erase_if(inside.Graph().nodes,
                  [](const model::Node& node) { return node.type == NodeType::Viewport; });

    return scene.Add(NodeType::Group, [&](model::Node& node) {
        auto& params = model::ParamsOf<GroupParams>(node);
        params.inner = inside.Graph();
        params.inputs = {{contrast, 0}};
        params.outputs = {{opacity, 0}};
        params.settings = {{contrast, 0, {}, "contrast"}};
        node.depths["contrast-1.contrast"] = 0.5f;
    });
}

} // namespace

TEST_CASE("group: its pins carry what the inner ports carry; its sliders are the inner settings",
          "[node:group]")
{
    test::NodeScene scene;
    const std::string group = MakeGroup(scene);
    const model::Node& node = scene.Node(group);

    CHECK(model::InputCount(node) == 2); // the pin, and the slider's modulation input
    CHECK(model::InputKind(node, 0) == PortKind::Picture);
    CHECK(model::InputKind(node, 1) == PortKind::Number);
    REQUIRE(model::Outputs(node).size() == 1);
    CHECK(model::OutputKind(node) == PortKind::Picture);
    CHECK(std::string(model::Outputs(node)[0].name) == "opacity-1");

    REQUIRE(model::ParamsFor(node).size() == 1);
    const model::ParamDef& slider = model::ParamsFor(node)[0];
    CHECK(std::string(slider.name) == "contrast-1.contrast");
    CHECK(std::string(slider.label) == "Contrast");
    CHECK(model::DepthOf(node, 0) == 0.5f);
}

TEST_CASE("group: its slider reaches the inner setting", "[node:group]")
{
    test::NodeScene scene;
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string group = MakeGroup(scene);
    model::Node& node = scene.Node(group);
    const model::ParamDef& slider = model::ParamsFor(node)[0];

    slider.set(node, slider, 4.f);
    CHECK(slider.get(node, slider) == 4.f);
    CHECK(model::ParamsOf<model::ContrastParams>(*model::InnerNode(node, "contrast-1")).contrast ==
          4.f);

    // A wire into the slider is kept by its name.
    REQUIRE(model::Connect(scene.Graph(), lfo, group, model::ParamInput(node, 0)));
    CHECK(scene.Graph().WireInto(group, 1)->param == "contrast-1.contrast");
}

TEST_CASE("group: a slider whose setting is gone keeps its wire and moves nothing", "[node:group]")
{
    test::NodeScene scene;
    model::Node& node = scene.Node(MakeGroup(scene));
    model::ParamsOf<GroupParams>(node).settings[0].param = "gone";

    const model::ParamDef& slider = model::ParamsFor(node)[0];
    CHECK(slider.lost);
    slider.set(node, slider, 4.f);
    CHECK(model::ParamsOf<model::ContrastParams>(*model::InnerNode(node, "contrast-1")).contrast ==
          1.f);
}

TEST_CASE("group: a pin that leads nowhere is an error", "[node:group]")
{
    test::NodeScene scene;
    model::Node& node = scene.Node(MakeGroup(scene));
    model::ParamsOf<GroupParams>(node).outputs[0].node = "gone";

    std::vector<model::GraphError> errors;
    model::Def(NodeType::Group).checkParams(node, errors);
    CHECK(test::Messages(errors) ==
          std::vector<std::string>{"Group: an output leads to \"gone\", which isn't inside it."});
}

TEST_CASE("group: saved and read back, standing alone", "[node:group]")
{
    test::NodeScene scene;
    const model::Node& node = scene.Node(MakeGroup(scene));
    model::Node read = test::RoundTrip(node);
    read.depths = node.depths; // saved beside the settings (test_node_types.cpp)
    CHECK(read == node);

    // The inner graph names only its own nodes.
    nlohmann::json object = nlohmann::json::object();
    model::Def(NodeType::Group).write(node, object);
    REQUIRE(object["inner"]["wires"].size() == 1);
    for (const auto& wire : object["inner"]["wires"])
    {
        CHECK(model::InnerNode(node, wire["from"]) != nullptr);
        CHECK(model::InnerNode(node, wire["to"]) != nullptr);
    }

    const auto loaded = model::ParsePerformance(model::SerializePerformance(scene.performance));
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes.at(0).graph == scene.Graph());
}

TEST_CASE("group: a nested group's pins and sliders reach through it", "[node:group]")
{
    test::NodeScene scene;
    const std::string inner = MakeGroup(scene);
    const model::Node innerNode = scene.Node(inner);
    std::erase_if(scene.Graph().nodes, [&](const model::Node& node) { return node.id == inner; });

    model::Graph inside;
    inside.nodes.push_back(innerNode);
    const std::string outer = scene.Add(NodeType::Group, [&](model::Node& node) {
        auto& params = model::ParamsOf<GroupParams>(node);
        params.inner = inside;
        params.outputs = {{inner, 0}};
        params.settings = {{inner, 0, {}, "contrast-1.contrast"}};
    });

    model::Node& node = scene.Node(outer);
    CHECK(model::OutputKind(node) == PortKind::Picture);
    const model::ParamDef& slider = model::ParamsFor(node)[0];
    slider.set(node, slider, 3.f);
    const model::Node* nested = model::InnerNode(node, inner);
    CHECK(
        model::ParamsOf<model::ContrastParams>(*model::InnerNode(*nested, "contrast-1")).contrast ==
        3.f);
    CHECK(test::RoundTrip(node) == node);
}

TEST_CASE("group: its input rows are named after the inner nodes; it's not in the Add menu",
          "[node:group]")
{
    test::NodeScene scene;
    const std::string group = MakeGroup(scene);
    test::FakeNodeContext context(scene);

    const auto inputs = app::NodeInputs(scene.Node(group), context);
    REQUIRE(inputs.size() == 1);
    CHECK(inputs[0].label == "Contrast");
    CHECK(app::Ui(NodeType::Group).folder == app::AddFolder::Routing);
    for (const auto& item : app::Ui(NodeType::Group).addItems)
        CHECK_FALSE(item.available(scene.Graph()));
}

TEST_CASE("group: its list shows each inner node's settings; ticking one shows it as a slider",
          "[node:group]")
{
    test::NodeScene scene;
    const std::string group = MakeGroup(scene);
    test::FakeNodeContext context(scene);
    test::HeadlessUi ui;

    const auto controls = app::NodeControls(scene.Node(group), context);
    const auto list = std::ranges::find(controls, app::Control::Kind::Custom, &app::Control::kind);
    REQUIRE(list != controls.end());
    const int popup = static_cast<int>(list - controls.begin());

    ui.Frame(context, group, popup);
    ui.Click(context, group, test::HeadlessUi::PopupLastRow(), popup); // Opacity's opacity

    REQUIRE(context.edits.size() == 1);
    CHECK(context.edits[0].label == "Show Slider on Group");
    CHECK(model::ShowsSetting(scene.Node(group), "opacity-1", "opacity"));
    REQUIRE(model::ParamsFor(scene.Node(group)).size() == 2);
    CHECK(std::string(model::ParamsFor(scene.Node(group))[1].name) == "opacity-1.opacity");
}
