// The Noise node's canvas UI: value or gradient, 2D or 3D, then its Scale and Seed sliders.
// Its model: model/nodes/NoiseNode.cpp.

#include "app/nodes/NodeUi.hpp"

#include <algorithm>

namespace gv::app::nodes {

namespace {

constexpr const char* kKinds[] = {"value", "gradient"}; // by NoiseKind
constexpr const char* kDimensions[] = {"2D", "3D"};

template <model::NoiseKind Kind>
void Configure(model::Node& node)
{
    model::ParamsOf<model::NoiseParams>(node).kind = Kind;
}

auto KindChoice() -> Control
{
    Control kind;
    kind.kind = Control::Kind::Choice;
    kind.id = "##kind";
    kind.options = kKinds;
    kind.radio = true;
    kind.get = [](const model::Node& node) { return static_cast<double>(model::ParamsOf<model::NoiseParams>(node).kind); };
    kind.set = [](model::Node& node, double value) {
        model::ParamsOf<model::NoiseParams>(node).kind = static_cast<model::NoiseKind>(std::clamp(static_cast<int>(value), 0, 1));
    };
    kind.undo = "Change Noise Kind";
    kind.tooltip = "Gradient noise is smoother, like clouds. Value noise is blobbier.";
    return kind;
}

auto DimensionsChoice() -> Control
{
    Control dimensions;
    dimensions.kind = Control::Kind::Choice;
    dimensions.id = "##dimensions";
    dimensions.options = kDimensions;
    dimensions.radio = true;
    dimensions.get = [](const model::Node& node) { return model::ParamsOf<model::NoiseParams>(node).threeD ? 1.0 : 0.0; };
    dimensions.set = [](model::Node& node, double value) { model::ParamsOf<model::NoiseParams>(node).threeD = value >= 0.5; };
    dimensions.undo = "Change Noise Dimensions";
    dimensions.tooltip = "3D noise is different at every depth too. Use it for 3D shapes, or "
                         "move through it with Draw field's Depth.";
    return dimensions;
}

} // namespace

auto NoiseUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Noise;
    ui.width = 210.f;
    ui.header = kHeaderField;
    ui.folder = AddFolder::Fields;
    ui.controls = {KindChoice(), DimensionsChoice(), {Control::Kind::Params}};
    ui.addItems = {
        {"Gradient noise", Configure<model::NoiseKind::Gradient>},
        {"Value noise", Configure<model::NoiseKind::Value>},
    };
    return ui;
}

} // namespace gv::app::nodes
