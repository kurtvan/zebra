#include "app/nodes/NodeUi.hpp"

#include "app/WireLook.hpp"
#include "model/nodes/LogicNode.hpp"

#include <algorithm>
#include <cmath>

namespace gv::app::nodes {

namespace {

using model::LogicOp;

template <LogicOp Op>
void Configure(model::Node& node)
{
    node.params = model::LogicDefaults(Op);
}

/// The node's output now: on or off, or a Counter's step.
void DrawOutput(const model::Node& node, NodeContext& context)
{
    const auto* params = std::get_if<model::LogicParams>(&node.params);
    if (params == nullptr || params->op != LogicOp::Counter)
    {
        DrawOnOff(node, context);
        return;
    }
    const auto signals = context.Signals();
    const auto it = signals.find(node.id);
    const int count = std::clamp(params->count, model::kMinLogicCount, model::kMaxLogicCount);
    const float value = it != signals.end() ? it->second : 0.f;
    const long step = std::lround(value * static_cast<float>(count - 1));
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(kNumberWire, "step %ld of %d = %.2f", step + 1, count, static_cast<double>(value));
}

} // namespace

auto LogicUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Logic;
    ui.width = 150.f;
    ui.header = ImVec4(0.55f, 0.32f, 0.14f, 0.60f);
    ui.folder = AddFolder::Signals;

    Control output;
    output.kind = Control::Kind::Custom;
    output.id = "##output";
    output.draw = DrawOutput;
    output.tooltip = "Its output now: on (1) or off (0), or a counter's step from 0 to 1. Wire it into a checkbox, a choice or any setting.";

    ui.controls = {{Control::Kind::Params}, output};
    ui.addItems = {
        {"AND", Configure<LogicOp::And>, "On while every input is on. A new input appears as you wire the last one."},
        {"OR", Configure<LogicOp::Or>, "On while any input is on. A new input appears as you wire the last one."},
        {"NOT", Configure<LogicOp::Not>, "On while its input is off, and off while it's on."},
        {"Toggle", Configure<LogicOp::Toggle>, "Flips on or off each time its input turns on: one kick drum hit on, the next off."},
        {"Counter", Configure<LogicOp::Counter>,
         "Steps each time its input turns on, going back to the first step after the last. Wire it into a choice to step through its options."},
    };
    return ui;
}

} // namespace gv::app::nodes
