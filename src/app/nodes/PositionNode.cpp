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
    ui.width = 140.f;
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
    axis.tooltip = "Which coordinate of each point the field is. z makes it a 3D field.";

    ui.controls = {axis};
    ui.addItems = {
        {"Position x", Configure<model::Axis::X>, "A field: at every point, that point's x (left to right). Start a field from here."},
        {"Position y", Configure<model::Axis::Y>, "A field: at every point, that point's y (bottom to top). Start a field from here."},
        {"Position z", Configure<model::Axis::Z>, "A 3D field: at every point, that point's z (depth). Start a field from here."},
    };
    return ui;
}

} // namespace gv::app::nodes
