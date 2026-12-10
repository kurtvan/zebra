// The field maths nodes (Add to Length): model/nodes/FieldMathNode.cpp,
// app/nodes/FieldMathNode.cpp. One node type, FieldMath. Their maths: field/test_field_maths.cpp.

#include "nodes/NodeTestKit.hpp"

#include "model/nodes/FieldMathNode.hpp"

using namespace gv;
using model::FieldMathParams;
using model::FieldOp;
using model::NodeType;

namespace {

auto AddField(test::NodeScene& scene, FieldOp op) -> std::string
{
    return scene.Add(NodeType::FieldMath, [op](model::Node& node) { node.params = model::FieldMathDefaults(op); });
}

/// The names of `node`'s params.
auto Params(const model::Node& node) -> std::vector<std::string>
{
    std::vector<std::string> names;
    for (const auto& param : model::ParamsFor(node))
        names.emplace_back(param.name);
    return names;
}

} // namespace

TEST_CASE("field maths: each operation's field inputs and settings, named after it", "[node:field_math]")
{
    test::NodeScene scene;
    const auto& mix = scene.Node(AddField(scene, FieldOp::Mix));
    CHECK(mix.id == "field-1");
    CHECK(model::Label(mix) == "Mix");
    CHECK(model::OutputKind(mix) == model::PortKind::Field);
    CHECK(Params(mix) == std::vector<std::string>{"a", "b", "by"});
    CHECK(model::InputKind(mix, 2) == model::PortKind::Field);
    CHECK(model::InputKind(mix, 3) == model::PortKind::Number); // a's number
    CHECK(Params(scene.Node(AddField(scene, FieldOp::Subtract))) == std::vector<std::string>{"a", "b"});
    CHECK(Params(scene.Node(AddField(scene, FieldOp::Remap))) == std::vector<std::string>{"a", "low", "high", "toLow", "toHigh"});
    CHECK(Params(scene.Node(AddField(scene, FieldOp::Smoothstep))) == std::vector<std::string>{"a", "low", "high"});
    CHECK(model::FieldMathDefaults(FieldOp::Multiply).b == 1.f); // a new one changes nothing
    CHECK(app::Ui(NodeType::FieldMath).addItems.size() == 25);
}

TEST_CASE("field maths: the functions' inputs, named for what they are, and their settings",
          "[node:field_math]")
{
    test::NodeScene scene;
    test::FakeNodeContext context(scene);
    const auto inputLabels = [&](FieldOp op) {
        std::vector<std::string> labels;
        for (const auto& input :
             app::Ui(NodeType::FieldMath).inputs(scene.Node(AddField(scene, op)), context))
            labels.push_back(input.label);
        return labels;
    };

    CHECK(inputLabels(FieldOp::Length) == std::vector<std::string>{"x", "y", "z"});
    CHECK(inputLabels(FieldOp::Atan2) == std::vector<std::string>{"y", "x"});
    CHECK(inputLabels(FieldOp::Sin) == std::vector<std::string>{"Input"});
    CHECK(inputLabels(FieldOp::Mod) == std::vector<std::string>{"a", "b"});

    CHECK(Params(scene.Node(AddField(scene, FieldOp::Length))) ==
          std::vector<std::string>{"a", "b", "c"});
    CHECK(Params(scene.Node(AddField(scene, FieldOp::Step))) ==
          std::vector<std::string>{"a", "edge"});
    CHECK(Params(scene.Node(AddField(scene, FieldOp::SmoothMin))) ==
          std::vector<std::string>{"a", "b", "smoothness"});
    CHECK(Params(scene.Node(AddField(scene, FieldOp::Floor))) == std::vector<std::string>{"a"});
    CHECK(model::Label(scene.Node(AddField(scene, FieldOp::SmoothMax))) == "Smooth max");
    CHECK(model::FieldMathDefaults(FieldOp::Pow).b == 2.f);
    CHECK(model::FieldMathDefaults(FieldOp::Log).a == 1.f); // the log of 1: 0
}

TEST_CASE("field maths: a wired field input hides its number; Number wires go into settings, fields don't", "[node:field_math]")
{
    test::NodeScene scene;
    const std::string add = AddField(scene, FieldOp::Add);
    const std::string x = scene.Add(NodeType::Position);
    const std::string lfo = scene.Add(NodeType::Lfo);
    REQUIRE(model::Connect(scene.Graph(), x, add, 1));
    REQUIRE(model::Connect(scene.Graph(), lfo, add, model::ParamInput(scene.Node(add), 0)));
    model::FollowWires(scene.Graph());
    CHECK(test::Messages(model::ValidateGraph(scene.Graph())).empty());
    const auto& node = scene.Node(add);
    CHECK(model::ParamsOf<FieldMathParams>(node).wiredFields == 2);
    CHECK(model::ParamsFor(node)[0].visible(node));
    CHECK_FALSE(model::ParamsFor(node)[1].visible(node));

    // Refused in plain words: a field into a number, a number into a field.
    const std::string opacity = scene.Add(NodeType::Opacity);
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), add, opacity, model::ParamInput(scene.Node(opacity), 0))) ==
          std::vector<std::string>{"Opacity: this input takes a number (from an LFO or an Envelope), not a field. A setting takes one number, "
                                   "and a field has one at every point."});
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), lfo, add, 0)) ==
          std::vector<std::string>{"Add: this input takes a field (a number at every point, from Position, Constant or field maths), not a "
                                   "number. Wire the number into a Constant, or into a setting."});
}

TEST_CASE("field maths: its settings' ranges, and saved and read back", "[node:field_math]")
{
    CHECK(test::ParamErrors(NodeType::FieldMath, [](model::Node& n) { n.params = model::FieldMathDefaults(FieldOp::Clamp); }).empty());
    CHECK(test::ParamErrors(NodeType::FieldMath, [](model::Node& n) {
              n.params = model::FieldMathDefaults(FieldOp::Clamp);
              model::ParamsOf<FieldMathParams>(n).high = 20.f;
          }) == std::vector<std::string>{"Clamp: high must be between -10 and 10."});

    test::NodeScene scene;
    auto& node = scene.Node(AddField(scene, FieldOp::Remap));
    model::ParamsOf<FieldMathParams>(node).toHigh = 4.f;
    CHECK(test::RoundTrip(node) == node);
    const auto [read, issues] = test::ReadNode(NodeType::FieldMath, {{"op", "spin"}});
    CHECK(model::ParamsOf<FieldMathParams>(read).op == FieldOp::Add);
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].message.find("(expected add, subtract,") != std::string::npos);
    CHECK(issues[0].message.find(", atan2 or length)") != std::string::npos);

    auto& smooth = scene.Node(AddField(scene, FieldOp::SmoothMin));
    model::ParamsOf<FieldMathParams>(smooth).smoothness = 0.7f;
    CHECK(test::RoundTrip(smooth) == smooth);
    auto& length = scene.Node(AddField(scene, FieldOp::Length));
    model::ParamsOf<FieldMathParams>(length).c = -2.f;
    CHECK(test::RoundTrip(length) == length);
    CHECK(test::ParamErrors(NodeType::FieldMath, [](model::Node& n) {
              n.params = model::FieldMathDefaults(FieldOp::SmoothMax);
              model::ParamsOf<FieldMathParams>(n).smoothness = -1.f;
          }) == std::vector<std::string>{"Smooth max: smoothness must be between 0 and 10."});
}
