#include "app/nodes/NodeUi.hpp"

#include <algorithm>

namespace gv::app::nodes {

namespace {

constexpr const char* kAxes[] = {"x", "y", "z"}; // by Axis

template <model::Axis Axis>
void Configure(model::Node& node)
{
    model::ParamsOf<model::PositionParams>(node).axis = Axis;
}

} // namespace

auto PositionUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Position;
    ui.width = 190.f;
    ui.header = kHeaderField;
    ui.folder = AddFolder::Fields;

    Control axis;
    axis.kind = Control::Kind::Choice;
    axis.id = "##axis";
    axis.options = kAxes;
    axis.radio = true;
    axis.get = [](const model::Node& node) { return static_cast<double>(model::ParamsOf<model::PositionParams>(node).axis); };
    axis.set = [](model::Node& node, double value) {
        model::ParamsOf<model::PositionParams>(node).axis = static_cast<model::Axis>(std::clamp(static_cast<int>(value), 0, 2));
    };
    axis.undo = "Change Position Axis";
    axis.tooltip = "Which way the numbers grow. x is left to right, y is bottom to top, and z "
                   "is depth, for 3D.";

    ui.controls = {axis};
    ui.addItems = {
        {"Position x", Configure<model::Axis::X>},
        {"Position y", Configure<model::Axis::Y>},
        {"Position z", Configure<model::Axis::Z>},
    };
    return ui;
}

} // namespace gv::app::nodes
