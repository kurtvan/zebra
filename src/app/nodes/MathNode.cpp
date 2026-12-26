#include "app/nodes/NodeUi.hpp"

#include "app/WireLook.hpp"
#include "model/nodes/MathNode.hpp"

namespace gv::app::nodes {

namespace {

using model::MathOp;

template <MathOp Op>
void Configure(model::Node& node)
{
    node.params = model::MathDefaults(Op);
}

/// While the node has no answer: why, and that it holds its last value.
auto HoldingNote(const model::Node& node, NodeContext& context) -> std::string
{
    const model::Node modulated = model::ModulatedNode(context.SceneGraph(), node, context.Signals());
    const char* holding = model::MathAnswerOf(model::ParamsOf<model::MathParams>(modulated)).holding;
    return holding != nullptr ? holding : "";
}

/// The node's value this frame.
void DrawValue(const model::Node& node, NodeContext& context)
{
    const auto signals = context.Signals();
    const auto it = signals.find(node.id);
    ImGui::TextColored(kNumberWire, "= %.3f", it != signals.end() ? static_cast<double>(it->second) : 0.0);
}

} // namespace

auto MathUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Math;
    ui.width = 160.f;
    ui.header = &Theme::nodeTitleNumber;
    ui.folder = AddFolder::Math;

    Control holding;
    holding.kind = Control::Kind::Text;
    holding.id = "##holding";
    holding.text = HoldingNote;

    Control value;
    value.kind = Control::Kind::Custom;
    value.id = "##value";
    value.draw = DrawValue;
    value.tooltip = "The answer now. It can go past 0 and 1, but a slider it moves stops at its "
                    "own ends.";

    ui.controls = {{Control::Kind::Params}, holding, value};
    ui.addItems = {
        {"Sum", Configure<MathOp::Sum>},           {"Difference", Configure<MathOp::Difference>},
        {"Multiply", Configure<MathOp::Multiply>}, {"Divide", Configure<MathOp::Divide>},
        {"Log", Configure<MathOp::Log>},           {"Absolute", Configure<MathOp::Absolute>},
        {"Sine", Configure<MathOp::Sine>},
    };
    return ui;
}

} // namespace gv::app::nodes
