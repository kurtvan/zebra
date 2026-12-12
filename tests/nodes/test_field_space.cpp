// The field space node: model/nodes/FieldSpaceNode.cpp, app/nodes/FieldSpaceNode.cpp. One node type,
// FieldSpace, does each space operation. Their maths: field/test_field_space.cpp.

#include "nodes/NodeTestKit.hpp"

#include "model/nodes/FieldSpaceNode.hpp"

using namespace gv;
using model::FieldSpaceParams;
using model::NodeType;
using model::SpaceOp;

namespace {

auto AddSpace(test::NodeScene& scene, SpaceOp op) -> std::string
{
    return scene.Add(NodeType::FieldSpace,
                     [op](model::Node& node) { node.params = model::FieldSpaceDefaults(op); });
}

auto Params(const model::Node& node) -> std::vector<std::string>
{
    std::vector<std::string> names;
    for (const auto& param : model::ParamsFor(node))
        names.emplace_back(param.name);
    return names;
}

} // namespace

TEST_CASE("field space: each operation's inputs and settings, named after it", "[node:field_space]")
{
    test::NodeScene scene;
    const auto& move = scene.Node(AddSpace(scene, SpaceOp::Move));
    CHECK(move.id == "space-1");
    CHECK(model::Label(move) == "Move");
    CHECK(model::OutputKind(move) == model::PortKind::Field);
    CHECK(model::InputKind(move, 0) == model::PortKind::Field);
    CHECK(model::InputKind(move, 1) == model::PortKind::Number); // x's own wire
    CHECK(Params(move) == std::vector<std::string>{"alongX", "alongY", "alongZ"});

    const auto& offset = scene.Node(AddSpace(scene, SpaceOp::Offset));
    CHECK(model::Label(offset) == "Offset");
    for (int i = 0; i < 4; ++i)
        CHECK(model::InputKind(offset, i) == model::PortKind::Field);
    CHECK(Params(offset) == std::vector<std::string>{"alongX", "alongY", "alongZ", "amount"});
    CHECK(Params(scene.Node(AddSpace(scene, SpaceOp::Repeat))) ==
          std::vector<std::string>{"alongX", "alongY", "alongZ", "mirror"});
    CHECK(Params(scene.Node(AddSpace(scene, SpaceOp::Polar))) ==
          std::vector<std::string>{"amount"});
    CHECK(model::FieldSpaceDefaults(SpaceOp::Scale).x == 1.f); // a new one changes nothing
    CHECK(app::Ui(NodeType::FieldSpace).folder == app::AddFolder::Fields);
    CHECK(app::Ui(NodeType::FieldSpace).addItems.size() == 7);
}

TEST_CASE("field space: a wire into an offset field hides its number", "[node:field_space]")
{
    test::NodeScene scene;
    const std::string offset = AddSpace(scene, SpaceOp::Offset);
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Noise), offset, 2));
    model::FollowWires(scene.Graph());
    CHECK(model::ParamsOf<FieldSpaceParams>(scene.Node(offset)).wiredFields == 0b100);
    CHECK(test::Messages(model::ValidateGraph(scene.Graph())).empty());
}

TEST_CASE("field space: saved and read back, with its operation; its ranges", "[node:field_space]")
{
    test::NodeScene scene;
    for (const SpaceOp op : {SpaceOp::Move, SpaceOp::Rotate, SpaceOp::Scale, SpaceOp::Offset,
                             SpaceOp::Repeat, SpaceOp::Periodic, SpaceOp::Polar})
    {
        auto& node = scene.Node(scene.Add(NodeType::FieldSpace, [op](model::Node& n) {
            n.params = model::FieldSpaceDefaults(op);
            auto& params = model::ParamsOf<FieldSpaceParams>(n);
            if (op == SpaceOp::Polar || op == SpaceOp::Offset)
                params.amount = 2.f; // the settings this op saves
            if (op != SpaceOp::Polar)
                params.x = 1.5f;
        }));
        CHECK(test::RoundTrip(node) == node);
    }
    CHECK(test::ParamErrors(NodeType::FieldSpace, [](model::Node& n) {
              n.params = model::FieldSpaceDefaults(SpaceOp::Scale);
              model::ParamsOf<FieldSpaceParams>(n).x = 0.f;
          }) == std::vector<std::string>{"Scale: scale x must be between 0.01 and 10."});
}
